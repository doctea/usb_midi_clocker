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
struct SaveableSettingBase;
struct ISaveableSettingHost;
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
	// Delete a clip. Main loop only (it frees memory); controllers use request_clear().
	void clear(uint8_t lane, int8_t row);
	// Delete a clip from loop(), e.g. a pad pressed while Clip Stop is held.
	void request_clear(uint8_t lane, int8_t row);
	// Scene Launch: every lane with a clip in this row launches it when the queued section starts.
	// Lanes with an empty slot carry on. Cheap, safe from controller callbacks.
	void launch_row(int8_t row);
	// The scene was cancelled (or Shift + Scene Launch): launches waiting for it are dropped.
	void cancel_row();

	bool has_clip(uint8_t lane, int8_t row) const;
	ClipPadState state(uint8_t lane, int8_t row) const;
	bool playing(uint8_t lane) const;		// a clip is playing on the lane
	bool changed(uint8_t lane) const;		// ...and the lane has been tweaked since
	bool stop_queued(uint8_t lane) const;
	const SL_SnapshotSet* snapshot(uint8_t lane, int8_t row) const;		// for the console

	uint16_t clip_count() const;
	size_t bytes_used() const;
	size_t setting_count(uint8_t lane, int8_t row) const;

	void loop();

	// Saved with the project, one file per clip in project<N>/clips. Loading replaces every clip and
	// stops following them; a clip only loads onto the behaviour it was stored from. Then it's as if
	// row 1 had been launched: lanes with a clip there take it at once (home is the project's
	// settings), the others keep the project's settings. A project with no clips gets row 1 filled
	// with each lane's starting state, so there's always a way back to it. Main loop only.
	bool save(int project_number);
	void load(int project_number);

	// For saving a project: the text of a lane setting's value from before its clip launched (home), so
	// the project file is the same whichever clips are playing. False if the lane isn't playing a clip,
	// or a clip doesn't change this setting: then the live value is the project's.
	bool project_value(ISaveableSettingHost* owner, SaveableSettingBase* setting, char* out, size_t out_size) const;

	// load() in two halves, so a project can switch at a phrase: stage_begin() and stage_step() (one
	// clip file per call, from the main loop) prepare the new project's clips without touching what's
	// playing; stage_commit() is the quick switch, straight after the new settings are applied. It
	// finishes any steps left first. stage_cancel() drops what was prepared. Main loop only.
	void stage_begin(int project_number);
	bool stage_step();		// false once there's nothing left to prepare
	void stage_commit();
	void stage_cancel();
	bool staging_now() const { return staging; }

	// Lanes with tweaks that saving would lose: they match neither their playing clip nor the project's
	// own sound for the lane (home). Checked now, not from the pulse. Main loop only.
	uint8_t unstored_lane_count() const;
	// Stores each of those lanes into its playing pad, as Shift + that pad would. Returns how many.
	// Main loop only.
	uint8_t store_unstored();
	// Or makes each lane's sound the project's (home, so Clip Stop goes back to it too). The clips
	// aren't changed, and nor is what you hear. Returns how many. Main loop only.
	uint8_t unstored_to_project();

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
	int8_t clear_requests[lane_count] = {
		ClipLane::none, ClipLane::none, ClipLane::none, ClipLane::none,
		ClipLane::none, ClipLane::none, ClipLane::none, ClipLane::none
	};
	int8_t scene_row = ClipLane::none;	// the row launch_row() queued, until its section starts
	// the playing clip's settings have been changed since; checked a lane at a time
	bool lane_changed[lane_count] = {};
	uint8_t changed_check_lane = 0;
	uint32_t changed_checked_at = 0;
	LaneNotice empty_lane_notice;
	// a project's clips being prepared, and the behaviour each lane's came from
	SL_SnapshotSet* staged[lane_count][row_count] = {};
	DeviceBehaviourUltimateBase* staged_owners[lane_count] = {};
	bool stage_found[lane_count][row_count] = {};
	bool staging = false;
	int stage_project = 0;
	uint8_t stage_lane = 0;
	int8_t stage_row = 0;
	unsigned stage_loaded = 0;		// a pad on a lane with nothing on it, to say so from loop()
	// Lanes of project parked_project whose clip files weren't loaded: their behaviour isn't on a
	// lane (or another lane's clips already took it). A save keeps those files, so the clips come
	// back once the behaviour is on a lane again. parked_labels: whose they are, for messages.
	bool parked[lane_count] = {};
	const char* parked_labels[lane_count] = {};
	int parked_project = -1;

	static bool valid(uint8_t lane, int8_t row);
	void forget_lane(uint8_t lane);
	void store(uint8_t lane, int8_t row);
	bool capture_into(uint8_t lane, int8_t row);
	unsigned keep_starting_state();
	unsigned launch_first_row();
	bool unstored(uint8_t lane) const;
	bool keep_home(uint8_t lane);
	void apply(uint8_t lane, SL_SnapshotSet* clip);
	void drop_home(uint8_t lane);
	void handle_bar(uint8_t lane, ClipLane::BarResult result);
	void follow_scene();
	void check_changed();
	bool stage_clip(uint8_t lane, int8_t row, const char* path);
	bool stage_lines(uint8_t lane, int8_t row, const char* path, const char** lines, size_t line_count);
	int8_t lane_for_staged_clips(uint8_t saved_lane, DeviceBehaviourUltimateBase* owner);
	bool lane_has_clips_to_save(uint8_t lane) const;
	void keep_parked_clips(int project_number, bool (&found)[lane_count][row_count]);
	void print_load_times();
};

extern SessionClips session_clips;

// The clips' pool and objects, for other Session parts that keep snapshots (scenes' modulation).
// Main loop only.
SL_SnapshotSet* session_snapshot_make();				// nullptr if they're all in use
void session_snapshot_release(SL_SnapshotSet* set);		// nullptr is fine
// Reads a whole text file (into the pool) and calls on_lines with its lines, split in place; returns
// what on_lines does, or false if the file can't be read. reading_us, if given, adds the time taken.
using SessionLinesFunction = bool (*)(const char** lines, size_t line_count, void* context);
bool session_read_lines(const char* path, SessionLinesFunction on_lines, void* context, uint32_t* reading_us = nullptr);

// The clips' fixed memory pool (reserved at link time, PSRAM on the Teensy 4.1): how much of it is
// in use, its size, and the biggest piece that could be taken now. For the console.
size_t session_clip_pool_used();
size_t session_clip_pool_size();
size_t session_clip_pool_largest_free();

#endif
