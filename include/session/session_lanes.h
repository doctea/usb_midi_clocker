#pragma once

// Session lanes: which behaviour sits on each of the 8 lanes, and which lane is selected.
// This is only the model. The menu, the APC40 and the serial console all call these functions.
// See docs/rescue/05-session-v1.md, step 2.

#include "Config.h"

#ifdef ENABLE_SESSION

#include <stdint.h>
#include "storage.h"
#include "behaviours/behaviour_base.h"		// LaneLock
#include "session/lane_knobs.h"

// Decides what mute will mean for a lane: generators have their outgoing connections paused,
// destinations their incoming ones.
enum class LaneRole : uint8_t {
	Generator,
	Destination
};

// A behaviour that may be put on a lane.
struct LaneCandidate {
	DeviceBehaviourUltimateBase* behaviour = nullptr;
	LaneRole role = LaneRole::Generator;
};

class SessionLanes : public SHDynamic<0, 8> {
public:
	static constexpr uint8_t lane_count = 8;
	static constexpr uint8_t max_candidates = 8;
	static constexpr int8_t no_candidate = -1;

	SessionLanes();

	// The hand-picked list of behaviours that can go on a lane.
	uint8_t candidate_count();
	const LaneCandidate* candidate(uint8_t index);
	int8_t find_candidate(const char* label);

	// A behaviour can only be on one lane: assigning it moves it off any other lane.
	bool assign(uint8_t lane, int8_t candidate_index);
	int8_t assigned_candidate(uint8_t lane) const;
	DeviceBehaviourUltimateBase* behaviour(uint8_t lane);
	const char* lane_label(uint8_t lane);	// the behaviour's label, or "" when empty

	#ifdef ENABLE_SCREEN
		// The behaviour's own colour, so a lane looks the same everywhere it is shown.
		uint16_t lane_colour(uint8_t lane, uint16_t empty_colour);
	#endif

	bool select(uint8_t lane);
	uint8_t selected() const { return selected_lane; }

	// Which device-knob page is showing (one per APC40 device bank button). It stays the same when
	// the lane changes, so the knobs always show the selected lane's page of that number.
	bool select_knob_page(uint8_t page);
	uint8_t knob_page() const { return selected_knob_page; }
	uint8_t knob_page_count(uint8_t lane);
	bool get_knob_page(uint8_t lane, uint8_t page_index, LaneKnobPage& page);

	// Lane lock goes straight to the behaviour, so it always matches locks made elsewhere (menus, APCMini).
	// Freeze: nothing changes. Lock: no mutation or edits, but modulation still applies.
	bool lane_lock_supported(uint8_t lane);
	bool lane_modulating_lock_supported(uint8_t lane);
	LaneLock lane_lock(uint8_t lane);
	bool lane_locked(uint8_t lane) { return lane_lock(lane) != LaneLock::Unlocked; }
	bool set_lane_lock(uint8_t lane, LaneLock lock);	// Locked falls back to Frozen where it isn't supported
	// The Record Arm gesture: on a frozen or locked lane it unlocks; otherwise it freezes, or locks when `modulating`.
	bool press_lane_lock(uint8_t lane, bool modulating);

	// Bumped whenever an assignment or the selection changes, so displays know to redraw.
	uint32_t revision() const { return change_revision; }

	// The last lock change made through the lanes, for session_loop() to announce; no_lane when none.
	static constexpr uint8_t no_lane = 255;
	volatile uint8_t lock_feedback_lane = no_lane;

	void setup_saveable_settings() override;

private:
	int8_t lanes[lane_count];
	volatile uint8_t selected_lane = 0;
	volatile uint8_t selected_knob_page = 0;
	volatile uint32_t change_revision = 0;
	char setting_labels[lane_count][8] = {};

	LaneCandidate candidates[max_candidates];
	uint8_t candidates_found = 0;

	void build_candidates();
};

extern SessionLanes session_lanes;

// Main-loop housekeeping, e.g. on-screen feedback for lane changes made from controller callbacks.
void session_loop();

#endif
