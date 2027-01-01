#pragma once

// Session lanes: which behaviour sits on each of the 8 lanes, and which lane is selected.
// This is only the model. The menu, the APC40 and the serial console all call these functions.
// See docs/rescue/05-session-v1.md, step 2.

#include "Config.h"

#ifdef ENABLE_SESSION

#include <stdint.h>
#include "storage.h"
#include "behaviours/behaviour_base.h"		// LaneLock, LaneRole
#include "session/lane_knobs.h"
#include "session/lock_button.h"
#include "session/lane_notice.h"

// A behaviour that may be put on a lane.
struct LaneCandidate {
	DeviceBehaviourUltimateBase* behaviour = nullptr;
	LaneRole role = LaneRole::Generator;
};

class SessionLanes : public SHDynamic<0, 8> {
public:
	static constexpr uint8_t lane_count = 8;
	static constexpr uint8_t max_candidates = 16;
	static constexpr int8_t no_candidate = -1;

	SessionLanes();

	// The behaviours that can go on a lane: every one whose get_lane_role() isn't None.
	uint8_t candidate_count();
	const LaneCandidate* candidate(uint8_t index);
	int8_t find_candidate(const char* label);

	// A behaviour can only be on one lane: assigning it moves it off any other lane.
	bool assign(uint8_t lane, int8_t candidate_index);
	int8_t assigned_candidate(uint8_t lane) const;
	DeviceBehaviourUltimateBase* behaviour(uint8_t lane);
	int8_t lane_of(const DeviceBehaviourUltimateBase* behaviour);	// the lane it's on, or -1
	const char* lane_label(uint8_t lane);	// the behaviour's label, or "" when empty
	const char* lane_title(uint8_t lane);	// the behaviour's label, or "(empty)", for showing
	static const char* lane_name(uint8_t lane);	// "Lane 1"
	LaneRole lane_role(uint8_t lane);		// None when empty

	#ifdef ENABLE_SCREEN
		// The behaviour's own colour, so a lane looks the same everywhere it is shown.
		uint16_t lane_colour(uint8_t lane, uint16_t empty_colour);
	#endif

	// Selecting a lane or knob page always shows what the knobs do, even when it was already selected,
	// so pressing the button again repeats the reminder.
	bool select(uint8_t lane);
	uint8_t selected() const { return selected_lane; }

	// Which device-knob page is showing (one per APC40 device bank button). Each lane remembers its own,
	// so selecting a lane brings back the page it was last on (page 1 to start with).
	bool select_knob_page(uint8_t page);
	uint8_t knob_page() const { return lane_knob_pages[selected_lane]; }
	uint8_t knob_page(uint8_t lane) const;
	uint8_t knob_page_count(uint8_t lane);
	bool get_knob_page(uint8_t lane, uint8_t page_index, LaneKnobPage& page);

	// Why turning a knob of a lane in this lock state isn't heard right now (e.g. "frozen", "master x0"),
	// or nullptr when it is. The turn is still kept, and is heard once the reason goes away.
	static const char* knob_held_reason(LaneLock lock, const LaneKnob& knob);

	// Lane lock goes straight to the behaviour, so it always matches locks made elsewhere (menus, APCMini).
	// Lock: keeps the current variation; modulation and knobs still work. Freeze: nothing changes.
	bool lane_lock_supported(uint8_t lane);
	bool lane_lock_without_freeze_supported(uint8_t lane);
	LaneLock lane_lock(uint8_t lane);
	bool set_lane_lock(uint8_t lane, LaneLock lock);	// Locked falls back to Frozen where it isn't supported
	// One-step version, for the console and menus: plain = Lock, shifted = Freeze. Each turns its own mode
	// on, or off when the lane is already in it.
	bool press_lane_lock(uint8_t lane, bool shifted);

	// The Record Arm gesture with long presses: press locks at once, holding upgrades to freeze. The
	// rules, and why a locked lane waits for release, are in session/lock_button.h.
	// Each returns true when the lane's lock changed.
	bool lock_button_pressed(uint8_t lane, bool shifted);
	bool lock_button_held(uint8_t lane);
	bool lock_button_released(uint8_t lane, bool was_held);

	// Bumped whenever an assignment or the selection changes, so displays know to redraw.
	uint32_t revision() const { return change_revision; }

	// Bumped by every select() or select_knob_page(), so session_loop() can show the knob page again.
	uint32_t knob_page_requests() const { return knob_page_request_count; }

	// The Session button. Each press shows the next menu page for the selected lane's current knob page
	// (e.g. TM 1, then TM 2), then goes back to where the menu was. "Back" goes there straight away.
	// Safe to call from controller callbacks: session_loop() does the jumps.
	void request_menu_page_next() { ++menu_next_request_count; }
	void request_menu_page_back() { ++menu_back_request_count; }
	uint32_t menu_page_next_requests() const { return menu_next_request_count; }
	uint32_t menu_page_back_requests() const { return menu_back_request_count; }

	// The last lock change made through the lanes, for session_loop() to announce.
	LaneNotice lock_notice;

	void setup_saveable_settings() override;

private:
	int8_t lanes[lane_count];
	volatile uint8_t selected_lane = 0;
	volatile uint8_t lane_knob_pages[lane_count] = {};
	volatile uint32_t change_revision = 0;
	volatile uint32_t knob_page_request_count = 0;
	volatile uint32_t menu_next_request_count = 0;
	volatile uint32_t menu_back_request_count = 0;
	char setting_labels[lane_count][8] = {};
	LockButton lock_buttons[lane_count];

	LaneCandidate candidates[max_candidates];
	uint8_t candidates_found = 0;

	void build_candidates();
};

extern SessionLanes session_lanes;

// Main-loop housekeeping, e.g. on-screen feedback for lane changes made from controller callbacks.
void session_loop();

#endif
