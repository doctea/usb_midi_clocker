#pragma once

// Session clips: each lane has a column of clip slots, one row per song section, so a row lines up
// with its Scene Launch button. A clip is a stored copy of the lane: its settings (base values, not
// modulation) and its variation. Launching one puts them back at the next bar, or with a long press
// at the next phrase. The rules are in session/clip_lane.h.
//
// Controllers and the console call press(), held(), released(), stop(), let_go() and clear(); the
// storing and launching is done by loop(), from the main loop, so presses are cheap and safe from
// controller callbacks.
// See docs/session-clips.md.

#include "Config.h"

#ifdef ENABLE_SESSION

#include <stddef.h>
#include <stdint.h>
#include "session/clip_lane.h"
#include "session/session_lanes.h"

class SL_SnapshotSet;
class DeviceBehaviourUltimateBase;

class SessionClips {
public:
	static constexpr uint8_t lane_count = SessionLanes::lane_count;
	static constexpr uint8_t row_count = 10;	// one per song section (NUM_SONG_SECTIONS)

	// A pad: store there if it's empty (or Shift), otherwise launch it at the next bar. Holding it
	// launches at the next phrase instead; tapping the queued pad again cancels it.
	void press(uint8_t lane, int8_t row, bool shifted);
	void held(uint8_t lane, int8_t row);
	void released(uint8_t lane, int8_t row, bool was_held);
	// Clip Stop: at the next bar, go home (back to how the lane was before its first clip launched).
	void stop(uint8_t lane);
	// Shift + Clip Stop: let go. The lane keeps its sound, no clip counts as playing, home is forgotten.
	void let_go(uint8_t lane);
	// Delete a clip. Main loop only (it frees memory).
	void clear(uint8_t lane, int8_t row);

	bool has_clip(uint8_t lane, int8_t row) const;
	ClipPadState state(uint8_t lane, int8_t row) const;
	bool playing(uint8_t lane) const;		// a clip is playing on the lane
	bool stop_queued(uint8_t lane) const;
	const SL_SnapshotSet* snapshot(uint8_t lane, int8_t row) const;		// for the console

	uint16_t clip_count() const;
	size_t bytes_used() const;
	size_t setting_count(uint8_t lane, int8_t row) const;

	void loop();

private:
	SL_SnapshotSet* clips[lane_count][row_count] = {};
	SL_SnapshotSet* homes[lane_count] = {};
	// the behaviour each lane's clips were stored from; when the lane gets a different one, they go
	DeviceBehaviourUltimateBase* owners[lane_count] = {};
	ClipLane lanes[lane_count];
	int8_t store_requests[lane_count] = {
		ClipLane::none, ClipLane::none, ClipLane::none, ClipLane::none,
		ClipLane::none, ClipLane::none, ClipLane::none, ClipLane::none
	};
	bool let_go_requests[lane_count] = {};
	int8_t empty_lane_pressed = -1;		// a pad on a lane with nothing on it, to say so from loop()

	static bool valid(uint8_t lane, int8_t row);
	void forget_lane(uint8_t lane);
	void store(uint8_t lane, int8_t row);
	bool keep_home(uint8_t lane);
	void apply(uint8_t lane, SL_SnapshotSet* clip);
	void drop_home(uint8_t lane);
};

extern SessionClips session_clips;

#endif
