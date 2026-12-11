#include "Config.h"

#if defined(ENABLE_SCREEN) && defined(ENABLE_SESSION)

#include <stdio.h>

#include "mymenu/menu_session.h"
#include "mymenu.h"
#include "menuitems_lambda.h"
#include "menuitems_lambda_selector.h"

#include "session/session_lanes.h"
#include "session/session_mutes.h"
#include "behaviours/behaviour_base.h"

// The selected-lane control, drawn in the colour of the behaviour on the selected lane.
class SelectedLaneControl : public LambdaNumberControl<int> {
public:
	SelectedLaneControl() : LambdaNumberControl<int>(
		"Selected lane",
		[](int lane) { session_lanes.select(static_cast<uint8_t>(lane - 1)); },
		[]() -> int { return session_lanes.selected() + 1; },
		nullptr,
		1,
		SessionLanes::lane_count,
		true,
		true
	) {}

	virtual int display(Coord pos, bool selected, bool opened) override {
		this->default_fg = session_lanes.lane_colour(session_lanes.selected(), C_WHITE);
		return LambdaNumberControl<int>::display(pos, selected, opened);
	}
};

// One lane's behaviour selector, drawn in that behaviour's colour.
class LaneAssignmentControl : public LambdaSelectorControl<int8_t> {
public:
	uint8_t lane;

	LaneAssignmentControl(const char* label, uint8_t lane) : LambdaSelectorControl<int8_t>(
		label,
		[lane](int8_t candidate_index) { session_lanes.assign(lane, candidate_index); },
		[lane]() -> int8_t { return session_lanes.assigned_candidate(lane); },
		nullptr,
		true
	), lane(lane) {}

	virtual int display(Coord pos, bool selected, bool opened) override {
		this->default_fg = session_lanes.lane_colour(this->lane, C_WHITE);
		return LambdaSelectorControl<int8_t>::display(pos, selected, opened);
	}

	// Select goes to the behaviour's page: the highlighted choice while open, otherwise the lane's behaviour.
	virtual MenuJumpLink get_jump_link(bool opened) override {
		DeviceBehaviourUltimateBase* target = nullptr;
		if (opened) {
			const int8_t candidate_index = this->get_value_for_index(this->get_internal_value());
			if (candidate_index != SessionLanes::no_candidate) {
				const LaneCandidate* candidate = session_lanes.candidate(static_cast<uint8_t>(candidate_index));
				if (candidate != nullptr)
					target = candidate->behaviour;
			}
		} else {
			target = session_lanes.behaviour(this->lane);
		}
		if (target == nullptr || target->routing_page_index < 0)
			return MenuJumpLink();
		return MenuJumpLink(menu->get_page(target->routing_page_index));
	}
};

// Session page: choose which behaviour sits on each lane, and which lane is selected.
void setup_menu_session() {
	menu->add_page("Session", C_WHITE, true, "Project");

	menu->add(new SelectedLaneControl());
	auto* lock = new LambdaSelectorControl<int8_t>(
		"Selected lane lock",
		[](int8_t value) { session_lanes.set_lane_lock(session_lanes.selected(), static_cast<LaneLock>(value)); },
		[]() -> int8_t { return static_cast<int8_t>(session_lanes.lane_lock(session_lanes.selected())); },
		nullptr,
		true
	);
	lock->add_available_value(static_cast<int8_t>(LaneLock::Unlocked), "Off");
	lock->add_available_value(static_cast<int8_t>(LaneLock::Locked), "Lock");
	lock->add_available_value(static_cast<int8_t>(LaneLock::Frozen), "Freeze");
	menu->add(lock);

	// mute and solo for the selected lane, the same as the APC40's Activator and Solo (docs/session-mute.md)
	auto* mute = new LambdaSelectorControl<int8_t>(
		"Selected lane mute",
		[](int8_t value) { session_mutes.set_muted(session_lanes.selected(), value != 0); },
		[]() -> int8_t { return static_cast<int8_t>(session_mutes.muted(session_lanes.selected())); },
		nullptr,
		true
	);
	mute->add_available_value(0, "Active");
	mute->add_available_value(1, "Muted");
	menu->add(mute);
	auto* solo = new LambdaSelectorControl<int8_t>(
		"Selected lane solo",
		// "Solo" solos just this lane, like a tap on its Solo button
		[](int8_t value) {
			if (value != 0)
				session_mutes.solo_only(session_lanes.selected());
			else
				session_mutes.set_soloed(session_lanes.selected(), false);
		},
		[]() -> int8_t { return static_cast<int8_t>(session_mutes.soloed(session_lanes.selected())); },
		nullptr,
		true
	);
	solo->add_available_value(0, "Off");
	solo->add_available_value(1, "Solo");
	menu->add(solo);

	static char lane_labels[SessionLanes::lane_count][8];
	for (uint8_t lane = 0; lane < SessionLanes::lane_count; ++lane) {
		snprintf(lane_labels[lane], sizeof(lane_labels[lane]), "Lane %u", static_cast<unsigned>(lane + 1));

		auto* selector = new LaneAssignmentControl(lane_labels[lane], lane);
		selector->add_available_value(SessionLanes::no_candidate, "None");
		for (uint8_t index = 0; index < session_lanes.candidate_count(); ++index)
			selector->add_available_value(static_cast<int8_t>(index), session_lanes.candidate(index)->behaviour->get_label());
		menu->add(selector);
	}
}

#endif
