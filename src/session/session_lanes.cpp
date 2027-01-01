#include "Config.h"
#include "ConfigMidi.h"

#ifdef ENABLE_SESSION

#include "session/session_lanes.h"

#include <initializer_list>
#include <stdio.h>
#include <string.h>

#include "behaviours/behaviour_base.h"
#include "behaviours/behaviour_manager.h"

#include "session/session_mutes.h"		// saved with the lanes

SessionLanes session_lanes;

SessionLanes::SessionLanes() {
	this->set_path_segment("session");
	for (uint8_t lane = 0; lane < lane_count; ++lane)
		lanes[lane] = no_candidate;
}

// Every behaviour that says it can go on a lane (get_lane_role()), generators first.
// The behaviours are created during setup, so the list is filled in on first use rather than at construction.
void SessionLanes::build_candidates() {
	if (
		candidates_found > 0
		|| behaviour_manager == nullptr
		|| behaviour_manager->behaviours == nullptr
	)
		return;

	for (LaneRole role : {LaneRole::Generator, LaneRole::Destination}) {
		for (DeviceBehaviourUltimateBase* behaviour : *behaviour_manager->behaviours) {
			if (
				behaviour == nullptr
				|| behaviour->get_lane_role() != role
				|| candidates_found >= max_candidates
			)
				continue;
			candidates[candidates_found].behaviour = behaviour;
			candidates[candidates_found].role = role;
			++candidates_found;
		}
	}
}

LaneRole SessionLanes::lane_role(uint8_t lane) {
	DeviceBehaviourUltimateBase* assigned = behaviour(lane);
	if (assigned == nullptr)
		return LaneRole::None;
	return assigned->get_lane_role();
}

uint8_t SessionLanes::candidate_count() {
	build_candidates();
	return candidates_found;
}

const LaneCandidate* SessionLanes::candidate(uint8_t index) {
	build_candidates();
	if (index >= candidates_found)
		return nullptr;
	return &candidates[index];
}

int8_t SessionLanes::find_candidate(const char* label) {
	if (label == nullptr || label[0] == '\0')
		return no_candidate;
	build_candidates();
	for (uint8_t index = 0; index < candidates_found; ++index) {
		if (strcmp(candidates[index].behaviour->get_label(), label) == 0)
			return static_cast<int8_t>(index);
	}
	return no_candidate;
}

bool SessionLanes::assign(uint8_t lane, int8_t candidate_index) {
	if (lane >= lane_count)
		return false;
	if (candidate_index != no_candidate && candidate(static_cast<uint8_t>(candidate_index)) == nullptr)
		return false;
	if (lanes[lane] == candidate_index)
		return true;

	// a behaviour can only be on one lane, so take it off any other lane first
	if (candidate_index != no_candidate) {
		for (uint8_t other = 0; other < lane_count; ++other) {
			if (lanes[other] == candidate_index)
				lanes[other] = no_candidate;
		}
	}
	lanes[lane] = candidate_index;
	++change_revision;
	return true;
}

int8_t SessionLanes::assigned_candidate(uint8_t lane) const {
	if (lane >= lane_count)
		return no_candidate;
	return lanes[lane];
}

int8_t SessionLanes::lane_of(const DeviceBehaviourUltimateBase* wanted) {
	if (wanted == nullptr)
		return -1;
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		if (behaviour(lane) == wanted)
			return static_cast<int8_t>(lane);
	}
	return -1;
}

DeviceBehaviourUltimateBase* SessionLanes::behaviour(uint8_t lane) {
	if (lane >= lane_count || lanes[lane] == no_candidate)
		return nullptr;
	const LaneCandidate* assigned = candidate(static_cast<uint8_t>(lanes[lane]));
	if (assigned == nullptr)
		return nullptr;
	return assigned->behaviour;
}

const char* SessionLanes::lane_label(uint8_t lane) {
	DeviceBehaviourUltimateBase* assigned = behaviour(lane);
	if (assigned == nullptr)
		return "";
	return assigned->get_label();
}

const char* SessionLanes::lane_title(uint8_t lane) {
	const char* label = lane_label(lane);
	if (label[0] == '\0')
		return "(empty)";
	return label;
}

const char* SessionLanes::lane_name(uint8_t lane) {
	static_assert(lane_count == 8, "one name per lane");
	static const char* const names[lane_count] = {
		"Lane 1", "Lane 2", "Lane 3", "Lane 4", "Lane 5", "Lane 6", "Lane 7", "Lane 8"
	};
	if (lane >= lane_count)
		return "Lane ?";
	return names[lane];
}

#ifdef ENABLE_SCREEN
	uint16_t SessionLanes::lane_colour(uint8_t lane, uint16_t empty_colour) {
		DeviceBehaviourUltimateBase* assigned = behaviour(lane);
		if (assigned == nullptr)
			return empty_colour;
		return assigned->colour;
	}
#endif

// Cheap enough to call from a controller callback; feedback is shown later by session_loop().
bool SessionLanes::select(uint8_t lane) {
	if (lane >= lane_count)
		return false;
	if (lane != selected_lane) {
		selected_lane = lane;
		++change_revision;
	}
	++knob_page_request_count;
	return true;
}

bool SessionLanes::select_knob_page(uint8_t page) {
	if (page >= LaneKnobPage::max_pages)
		return false;
	const uint8_t lane = selected_lane;
	if (page != lane_knob_pages[lane]) {
		lane_knob_pages[lane] = page;
		++change_revision;
	}
	++knob_page_request_count;
	return true;
}

uint8_t SessionLanes::knob_page(uint8_t lane) const {
	if (lane >= lane_count)
		return 0;
	return lane_knob_pages[lane];
}

uint8_t SessionLanes::knob_page_count(uint8_t lane) {
	DeviceBehaviourUltimateBase* assigned = behaviour(lane);
	if (assigned == nullptr)
		return 0;
	return assigned->get_lane_knob_page_count();
}

bool SessionLanes::get_knob_page(uint8_t lane, uint8_t page_index, LaneKnobPage& page) {
	DeviceBehaviourUltimateBase* assigned = behaviour(lane);
	if (assigned == nullptr)
		return false;
	return assigned->get_lane_knob_page(page_index, page);
}

const char* SessionLanes::knob_held_reason(LaneLock lock, const LaneKnob& knob) {
	if (
		knob.frozen_with_lane
		&& lock == LaneLock::Frozen
	)
		return lane_lock_name(LaneLock::Frozen);
	if (knob.hold_source != nullptr)
		return knob.hold_source->knob_held_reason();
	return nullptr;
}

bool SessionLanes::lane_lock_supported(uint8_t lane) {
	DeviceBehaviourUltimateBase* assigned = behaviour(lane);
	return assigned != nullptr && assigned->supports_lane_lock();
}

bool SessionLanes::lane_lock_without_freeze_supported(uint8_t lane) {
	DeviceBehaviourUltimateBase* assigned = behaviour(lane);
	return assigned != nullptr && assigned->supports_lane_lock_without_freeze();
}

LaneLock SessionLanes::lane_lock(uint8_t lane) {
	if (!lane_lock_supported(lane))
		return LaneLock::Unlocked;
	return behaviour(lane)->get_lane_lock();
}

// Cheap (sets the patterns' lock flags), so it is safe from a controller callback.
bool SessionLanes::set_lane_lock(uint8_t lane, LaneLock lock) {
	if (!lane_lock_supported(lane))
		return false;
	if (lock == LaneLock::Locked && !lane_lock_without_freeze_supported(lane))
		lock = LaneLock::Frozen;
	behaviour(lane)->set_lane_lock(lock);
	lock_notice.post(lane);
	return true;
}

bool SessionLanes::press_lane_lock(uint8_t lane, bool shifted) {
	if (!lane_lock_supported(lane))
		return false;
	LaneLock wanted = LaneLock::Locked;
	if (
		shifted
		|| !lane_lock_without_freeze_supported(lane)
	)
		wanted = LaneLock::Frozen;
	if (lane_lock(lane) == wanted)
		return set_lane_lock(lane, LaneLock::Unlocked);
	return set_lane_lock(lane, wanted);
}

bool SessionLanes::lock_button_pressed(uint8_t lane, bool shifted) {
	if (!lane_lock_supported(lane))
		return false;
	LaneLock result;
	const bool change = lock_buttons[lane].pressed(
		lane_lock(lane),
		shifted,
		lane_lock_without_freeze_supported(lane),
		result
	);
	if (!change)
		return false;
	return set_lane_lock(lane, result);
}

bool SessionLanes::lock_button_held(uint8_t lane) {
	if (lane >= lane_count)
		return false;
	LaneLock result;
	if (!lock_buttons[lane].held(result))
		return false;
	return set_lane_lock(lane, result);
}

bool SessionLanes::lock_button_released(uint8_t lane, bool was_held) {
	if (lane >= lane_count)
		return false;
	LaneLock result;
	if (!lock_buttons[lane].released(was_held, result))
		return false;
	return set_lane_lock(lane, result);
}

// Assignments are saved by behaviour label, e.g. "lane_1=Euclidian Rhythms", so they survive code changes.
// They're system settings, the same for every song: a new song keeps them, and loading a song doesn't
// change them (its clips only load onto lanes with the behaviour they were stored from). Mute and solo
// stay with each song.
void SessionLanes::setup_saveable_settings() {
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		snprintf(setting_labels[lane], sizeof(setting_labels[lane]), "lane_%u", static_cast<unsigned>(lane + 1));
		register_setting(
			new LSaveableSetting<const char*>(
				setting_labels[lane],
				"Session",
				nullptr,
				[this, lane](const char* label) { this->assign(lane, this->find_candidate(label)); },
				[this, lane]() -> const char* { return this->lane_label(lane); }
			),
			SL_SCOPE_SYSTEM
		);
	}
	// mute and solo, as lanes in bits (bit 0 = lane 1); the rules are in session/session_mutes.h
	register_setting(
		new LSaveableSetting<uint8_t>(
			"muted_lanes",
			"Session",
			nullptr,
			[](uint8_t mask) { session_mutes.set_muted_mask(mask); },
			[]() -> uint8_t { return session_mutes.muted_mask(); }
		),
		SL_SCOPE_PROJECT
	);
	register_setting(
		new LSaveableSetting<uint8_t>(
			"soloed_lanes",
			"Session",
			nullptr,
			[](uint8_t mask) { session_mutes.set_soloed_mask(mask); },
			[]() -> uint8_t { return session_mutes.soloed_mask(); }
		),
		SL_SCOPE_PROJECT
	);
}

#endif
