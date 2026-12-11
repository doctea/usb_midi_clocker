#include "session/session_mutes.h"

#ifdef ENABLE_SESSION

#include <Arduino.h>
#include <stdio.h>
#include "midi/midi_mapper_matrix_manager.h"
#include "behaviours/behaviour_base.h"
#include "session/session_flash.h"

extern MIDIMatrixManager *midi_matrix_manager;

SessionMutes session_mutes;

void SessionMutes::changed(uint8_t lane, bool solo) {
	++change_revision;
	feedback_lane = lane;
	feedback_solo = solo;
}

void SessionMutes::press_mute(uint8_t lane, bool at_bar) {
	const uint8_t bit = lane_bit(lane);
	if (bit == 0)
		return;
	if (at_bar)
		mute_toggles_at_bar ^= bit;
	else {
		mute_toggles_at_bar &= ~bit;
		muted_lanes ^= bit;
	}
	changed(lane, false);
}

// The soloed lanes, now or (at_bar) at the next bar; a change that undoes a waiting one cancels it.
void SessionMutes::apply_solo(uint8_t lane, uint8_t soloed, bool at_bar) {
	if (at_bar) {
		pending_soloed = soloed;
		pending_solo_lane = lane;
		solo_pending = soloed != soloed_lanes;
	} else {
		solo_pending = false;
		soloed_lanes = soloed;
	}
	changed(lane, true);
}

void SessionMutes::press_solo(uint8_t lane, bool at_bar) {
	if (lane_bit(lane) == 0)
		return;
	// Shift on the first press decides when the whole gesture takes effect
	if (!solo_buttons.any_held())
		solo_gesture_at_bar = at_bar;
	const uint8_t before = solo_target();
	const uint8_t after = solo_buttons.pressed(lane, before);
	if (after == before)
		return;
	apply_solo(lane, after, solo_gesture_at_bar);
}

void SessionMutes::release_solo(uint8_t lane) {
	const uint8_t before = solo_target();
	const uint8_t after = solo_buttons.released(lane, before);
	if (after == before)
		return;
	apply_solo(lane, after, solo_gesture_at_bar);
}

void SessionMutes::set_muted(uint8_t lane, bool muted) {
	const uint8_t bit = lane_bit(lane);
	if (bit == 0)
		return;
	mute_toggles_at_bar &= ~bit;
	if (muted)
		muted_lanes |= bit;
	else
		muted_lanes &= ~bit;
	changed(lane, false);
}

void SessionMutes::set_soloed(uint8_t lane, bool soloed, bool at_bar) {
	const uint8_t bit = lane_bit(lane);
	if (bit == 0)
		return;
	uint8_t target = solo_target();
	if (soloed)
		target |= bit;
	else
		target &= ~bit;
	apply_solo(lane, target, at_bar);
}

void SessionMutes::solo_only(uint8_t lane) {
	const uint8_t bit = lane_bit(lane);
	if (bit == 0)
		return;
	apply_solo(lane, bit, false);
}

void SessionMutes::set_muted_mask(uint8_t mask) {
	muted_lanes = mask;
	mute_toggles_at_bar = 0;
	++change_revision;
}

void SessionMutes::set_soloed_mask(uint8_t mask) {
	soloed_lanes = mask;
	solo_pending = false;
	++change_revision;
}

// Works out, for every connection, whether mute/solo silences it, and tells the matrix.
void SessionMutes::sync() {
	if (midi_matrix_manager == nullptr)
		return;
	MIDIMatrixManager &matrix = *midi_matrix_manager;

	LaneMuteState state;
	state.muted = muted_lanes;
	state.soloed = soloed_lanes;
	MIDIEndpointOwner* owners[lane_count] = {};
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		DeviceBehaviourUltimateBase* behaviour = session_lanes.behaviour(lane);
		if (behaviour == nullptr)
			continue;
		owners[lane] = behaviour;
		const LaneCandidate* candidate = session_lanes.candidate(session_lanes.assigned_candidate(lane));
		if (
			candidate != nullptr
			&& candidate->role == LaneRole::Destination
		)
			state.destinations |= lane_bit(lane);
	}

	// lanes as bits, for an endpoint owner
	auto lanes_owned_by = [&owners](const MIDIEndpointOwner* owner) -> uint8_t {
		uint8_t lanes = 0;
		if (owner == nullptr)
			return lanes;
		for (uint8_t lane = 0; lane < lane_count; ++lane) {
			if (owners[lane] == owner)
				lanes |= lane_bit(lane);
		}
		return lanes;
	};

	uint16_t silenced = 0;
	for (source_id_t source = 0; source < matrix.sources_count; ++source) {
		const uint8_t from_lanes = lanes_owned_by(matrix.get_source_owner(source));

		// collected first, so the connections aren't changed while being walked
		target_id_t targets[MAX_NUM_TARGETS];
		bool silence[MAX_NUM_TARGETS];
		uint8_t count = 0;
		matrix.for_each_connection_from(source, [&](const MIDIMatrixManager::connection_t &connection) {
			if (count >= MAX_NUM_TARGETS)
				return;
			const uint8_t to_lanes = lanes_owned_by(matrix.get_target_owner(connection.target));
			targets[count] = connection.target;
			silence[count] = lane_connection_silenced(state, from_lanes, to_lanes, connection.policy.follow_solo);
			++count;
		});
		for (uint8_t index = 0; index < count; ++index) {
			matrix.set_silenced(source, targets[index], silence[index]);
			if (silence[index])
				++silenced;
		}
	}
	silenced_connections = silenced;
}

// Under the lane's heading: "muted" / "active", or "soloed" / "solo off"; "... at the bar" while waiting.
void SessionMutes::announce(uint8_t lane, bool solo) {
	static constexpr uint32_t mute_message_key = 0x4d555445u;	// "MUTE"
	char text[32];
	if (solo) {
		const char* state = "solo off";
		if (solo_target() & lane_bit(lane))
			state = "soloed";
		const char* when = "";
		if (solo_waiting(lane))
			when = " at the bar";
		snprintf(text, sizeof(text), "%s%s", state, when);
	} else {
		// as it will be after the bar, if a change is waiting
		const bool waiting = mute_waiting(lane);
		const char* state = "active";
		if (muted(lane) != waiting)
			state = "muted";
		const char* when = "";
		if (waiting)
			when = " at the bar";
		snprintf(text, sizeof(text), "%s%s", state, when);
	}
	flash_lane(lane, text, mute_message_key);
}

void SessionMutes::loop() {
	// called every loop, so it knows when each bar comes round
	bool on_phrase = false;
	const bool bar_due = bar.due(on_phrase);
	if (
		bar_due
		&& mute_toggles_at_bar != 0
	) {
		const uint8_t mute_toggles = mute_toggles_at_bar;
		mute_toggles_at_bar = 0;
		muted_lanes ^= mute_toggles;
		for (uint8_t lane = 0; lane < lane_count; ++lane) {
			if (mute_toggles & lane_bit(lane))
				changed(lane, false);
		}
	}
	if (
		bar_due
		&& solo_pending
	) {
		solo_pending = false;
		soloed_lanes = pending_soloed;
		changed(pending_solo_lane, true);
	}

	uint32_t routing_revision = 0;
	if (midi_matrix_manager != nullptr)
		routing_revision = midi_matrix_manager->routing_revision;
	if (
		!synced
		|| synced_revision != change_revision
		|| synced_routing_revision != routing_revision
		|| synced_lanes_revision != session_lanes.revision()
	) {
		synced = true;
		synced_revision = change_revision;
		synced_routing_revision = routing_revision;
		synced_lanes_revision = session_lanes.revision();
		sync();
	}

	if (feedback_lane != no_lane) {
		const uint8_t lane = feedback_lane;
		feedback_lane = no_lane;
		announce(lane, feedback_solo);
	}
}

#endif
