#include "Config.h"
#include "ConfigMidi.h"		// defines ENABLE_NEUTRON etc.

#ifdef ENABLE_SESSION

#include "session/session_lanes.h"

#include <stdio.h>
#include <string.h>

#include "behaviours/behaviour_base.h"
#ifdef ENABLE_EUCLIDIAN
	#include "behaviours/behaviour_euclidianrhythms.h"
#endif
#ifdef ENABLE_FLEXIARP
	#include "behaviours/behaviour_flexiarp.h"
#endif
#ifdef ENABLE_TURINGMACHINE
	#include "behaviours/behaviour_turingmachine.h"
#endif
#ifdef ENABLE_PROGRESSION
	#include "behaviours/behaviour_progression.h"
#endif
#ifdef ENABLE_SKULPTSYNTH
	#include "behaviours/behaviour_skulptsynth.h"
#endif
#ifdef ENABLE_NEUTRON
	#include "behaviours/behaviour_neutron.h"
#endif

#ifdef ENABLE_SCREEN
	#include "menu_flash.h"
#endif

SessionLanes session_lanes;

SessionLanes::SessionLanes() {
	this->set_path_segment("session");
	for (uint8_t lane = 0; lane < lane_count; ++lane)
		lanes[lane] = no_candidate;
}

// The behaviours are created during setup, so the list is filled in on first use rather than at construction.
void SessionLanes::build_candidates() {
	if (candidates_found > 0)
		return;

	auto add = [this](DeviceBehaviourUltimateBase* behaviour, LaneRole role) {
		if (behaviour == nullptr || candidates_found >= max_candidates)
			return;
		candidates[candidates_found].behaviour = behaviour;
		candidates[candidates_found].role = role;
		++candidates_found;
	};

	#ifdef ENABLE_EUCLIDIAN
		add(behaviour_euclidianrhythms, LaneRole::Generator);
	#endif
	#ifdef ENABLE_FLEXIARP
		add(behaviour_flexiarp, LaneRole::Generator);
	#endif
	#ifdef ENABLE_TURINGMACHINE
		add(behaviour_turingmachine, LaneRole::Generator);
	#endif
	#ifdef ENABLE_PROGRESSION
		add(behaviour_progression, LaneRole::Generator);
	#endif
	#ifdef ENABLE_SKULPTSYNTH
		add(behaviour_skulptsynth, LaneRole::Destination);
	#endif
	#ifdef ENABLE_NEUTRON
		add(behaviour_neutron, LaneRole::Destination);
	#endif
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
	return true;
}

// Assignments are saved by behaviour label, e.g. "lane_1=Euclidian Rhythms", so they survive code changes.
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
			SL_SCOPE_PROJECT
		);
	}
}

void session_loop() {
	#ifdef ENABLE_SCREEN
		static uint8_t reported_lane = 0;
		static bool reported_once = false;

		const uint8_t lane = session_lanes.selected();
		if (reported_once && lane == reported_lane)
			return;
		const bool first_pass = !reported_once;
		reported_lane = lane;
		reported_once = true;
		if (first_pass)
			return;		// don't announce the default selection at startup

		const char* label = session_lanes.lane_label(lane);
		if (label[0] == '\0')
			label = "(empty)";
		char source[MENU_FLASH_SOURCE_MAX];
		snprintf(source, sizeof(source), "Lane %u", static_cast<unsigned>(lane + 1));
		MenuFlashMessage message(source, label, DEFAULT_FLASH_MESSAGE_MS, session_lanes.lane_colour(lane, C_WHITE));
		message.update_key = 0x4c414e45u;	// "LANE": a newer selection replaces the visible message
		message_flash(message);
	#endif
}

#endif
