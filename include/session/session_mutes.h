#pragma once

// Session lane mute and solo (docs/session-mute.md). A muted generator lane's outgoing connections are
// silenced, a muted destination lane's incoming ones. While any lane is soloed, only connections to or
// from a soloed lane play (plus connections not on a lane, unless they're set to follow solo).
// The rules are in session/lane_mute.h.
//
// It silences connections in the routing matrix without changing their saved settings, so pauses set
// by hand are left alone. Which lanes are muted and soloed is saved with the project (by SessionLanes).
//
// Presses are cheap and safe from controller callbacks; loop() (main loop) updates the matrix.

#include "Config.h"

#ifdef ENABLE_SESSION

#include <stdint.h>
#include "session/bar_due.h"
#include "session/lane_mute.h"
#include "session/solo_buttons.h"
#include "session/lane_notice.h"
#include "session/session_lanes.h"

class SessionMutes {
public:
	static constexpr uint8_t lane_count = SessionLanes::lane_count;
	static constexpr uint8_t no_lane = 255;

	// Activator: toggles now, or with at_bar (Shift) at the next bar. Pressing again before then
	// cancels it.
	void press_mute(uint8_t lane, bool at_bar);
	// Solo buttons, with the rules in session/solo_buttons.h. With at_bar (Shift) on the first press,
	// the whole change waits for the next bar.
	void press_solo(uint8_t lane, bool at_bar);
	void release_solo(uint8_t lane);
	// The controller went away mid-press: no releases will come.
	void forget_solo_buttons() { solo_buttons.forget(); }
	void set_muted(uint8_t lane, bool muted);
	// Just this lane; the others stay as they are.
	void set_soloed(uint8_t lane, bool soloed, bool at_bar = false);
	// Solo or unsolo just this lane, from how it will be after the bar if a change is waiting.
	void toggle_soloed(uint8_t lane, bool at_bar = false) {
		set_soloed(lane, (solo_target() & lane_bit(lane)) == 0, at_bar);
	}
	// This lane and no others, like a tap on its Solo button.
	void solo_only(uint8_t lane);

	bool muted(uint8_t lane) const { return lane_bit(lane) & muted_lanes; }
	bool soloed(uint8_t lane) const { return lane_bit(lane) & soloed_lanes; }
	bool mute_waiting(uint8_t lane) const { return lane_bit(lane) & mute_toggles_at_bar; }
	bool solo_waiting(uint8_t lane) const {
		if (!solo_pending)
			return false;
		return lane_bit(lane) & (pending_soloed ^ soloed_lanes);
	}

	// For saving: lanes as bits, bit 0 = lane 1.
	uint8_t muted_mask() const { return muted_lanes; }
	uint8_t soloed_mask() const { return soloed_lanes; }
	void set_muted_mask(uint8_t mask);
	void set_soloed_mask(uint8_t mask);

	// How many connections are silenced right now, for the console.
	uint16_t silenced_count() const { return silenced_connections; }

	// Bumped by every change, so displays know to redraw.
	uint32_t revision() const { return change_revision; }

	void loop();

private:
	volatile uint8_t muted_lanes = 0;
	volatile uint8_t soloed_lanes = 0;
	volatile uint8_t mute_toggles_at_bar = 0;
	// the soloed lanes waiting for the bar, if solo_pending
	volatile bool solo_pending = false;
	volatile uint8_t pending_soloed = 0;
	uint8_t pending_solo_lane = no_lane;			// the lane to announce when they arrive
	SoloButtons solo_buttons;
	bool solo_gesture_at_bar = false;				// Shift was held on a gesture's first Solo press
	volatile uint32_t change_revision = 0;
	// the last lane changed, for loop() to announce: its mute, or its solo
	enum : uint8_t { notice_mute, notice_solo };
	LaneNotice notice;

	BarDue bar;
	bool synced = false;
	uint32_t synced_revision = 0;
	uint32_t synced_routing_revision = 0;
	uint32_t synced_lanes_revision = 0;
	uint16_t silenced_connections = 0;

	static uint8_t lane_bit(uint8_t lane) {
		if (lane >= lane_count)
			return 0;
		return static_cast<uint8_t>(1u << lane);
	}
	void changed(uint8_t lane, bool solo);
	// the soloed lanes as they are, or as they will be at the bar
	uint8_t solo_target() const {
		if (solo_pending)
			return pending_soloed;
		return soloed_lanes;
	}
	void apply_solo(uint8_t lane, uint8_t soloed, bool at_bar);
	void sync();
	void announce(uint8_t lane, bool solo);
};

extern SessionMutes session_mutes;

#endif
