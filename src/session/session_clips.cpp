#include "session/session_clips.h"

#ifdef ENABLE_SESSION

#include <Arduino.h>
#include <string.h>
#include <new>
#include <shared_debug.h>
#include "bpm.h"
#include "session/bar_due.h"
#include "saveloadlib.h"
#include "behaviours/behaviour_base.h"
#include "session/session_flash.h"
#include "session/clip_pool.h"
#include "project_backup.h"		// copy_sd_file()
#ifdef ENABLE_PROGRESSION
	#include "session/session_scenes.h"
	#include "behaviours/behaviour_progression.h"
#endif
#include "storage.h"
#include "project_index_core.h"	// parse_numbered_name
#ifdef ENABLE_SD
	#include "sd_listing.h"
#endif

SessionClips session_clips;

// Where a project load's clip time goes, in microseconds: printed after each load, to see what could
// be prepared ahead of a switch (finding, reading, building) and what can't (launching row 1, split
// into its steps).
struct ClipLoadTimes {
	uint32_t finding = 0;		// listing the clips folder
	uint32_t reading = 0;		// opening, reading and splitting the files
	uint32_t building = 0;		// capture_text: the clips from the lines
	uint32_t launching = 0;		// launch_first_row or keep_starting_state, all of it
	uint32_t keeping_home = 0;	// ...of which: capturing each lane's home
	uint32_t beginning = 0;		// ...begin_clip_launch (unlocking)
	uint32_t applying = 0;		// ...apply_strict (the settings)
	uint32_t ending = 0;		// ...end_clip_launch (variation, recompute, relock)
	uint32_t allocations_before = 0;	// clip_alloc / clip_free counts when the load started
	uint32_t frees_before = 0;
};
static ClipLoadTimes load_times;

// What a clip holds: the lane's settings tagged SL_SCOPE_CLIP, i.e. its sound and its variation (a
// Euclidean lane's "Variation", a Turing pattern's notes). Settings a clip must not change (lock and
// freeze, modulation slots, parameter ranges, wiring) are saved per scene without that tag.
// "clips scope <lane>" lists them.
static constexpr sl_scope_t clip_scope = SL_SCOPE_CLIP;

// Clips never use the heap after setup: their memory is one pool reserved at link time (PSRAM on
// the Teensy 4.1), and the clip objects are a fixed set. The pool's table of pieces is in fast RAM.
// 384KB: project 1 (6 clips plus homes) used 18.8KB, so every pad on every lane plus a second
// project being prepared is about 270KB at that size, with room for bigger clips.
#ifndef SESSION_CLIP_POOL_BYTES
	#define SESSION_CLIP_POOL_BYTES (384u * 1024u)
#endif
// every clip and home, a project's worth more being prepared for a switch, and a few
// short-lived pieces (a clip file being read, a clip being applied)
// ...and the scenes' modulation (session_scene_context.cpp): the project's, each scene's, and three
// to work in
static constexpr uint16_t scene_set_count = 1 + SessionClips::row_count + 3;	// a row per scene
static constexpr uint16_t clip_set_count = SessionClips::lane_count * (SessionClips::row_count * 2 + 1) + scene_set_count;
static constexpr uint16_t clip_piece_count = clip_set_count + 8;

#if defined(ARDUINO_TEENSY41)
	EXTMEM static unsigned char clip_memory[SESSION_CLIP_POOL_BYTES] __attribute__((aligned(8)));
#else
	static unsigned char clip_memory[SESSION_CLIP_POOL_BYTES] __attribute__((aligned(8)));
#endif
static ClipPool<clip_piece_count> clip_pool(clip_memory, sizeof(clip_memory));

// Counted, so a load can say how many pieces it took.
static uint32_t clip_allocations = 0;
static uint32_t clip_frees = 0;
static bool clip_pool_full_warned = false;

static void* clip_alloc(size_t size) {
	++clip_allocations;
	void* piece = clip_pool.allocate(size);
	if (
		piece == nullptr
		&& !clip_pool_full_warned
	) {
		clip_pool_full_warned = true;
		Warn_printf(
			F("Clips: the clip memory is full (%u of %u bytes in %u pieces; wanted %u)\n"),
			static_cast<unsigned>(clip_pool.bytes_used()),
			static_cast<unsigned>(clip_pool.size()),
			static_cast<unsigned>(clip_pool.pieces_used()),
			static_cast<unsigned>(size)
		);
	}
	return piece;
}

static void clip_free(void* memory) {
	if (memory == nullptr)
		return;
	++clip_frees;
	if (!clip_pool.release(memory))
		Warn_printf(F("Clips: freeing memory that isn't the clips' (%p)\n"), memory);
	clip_pool_full_warned = false;
}

// The clip objects: a fixed set, made in place.
alignas(SL_SnapshotSet) static unsigned char clip_set_storage[clip_set_count][sizeof(SL_SnapshotSet)];
static bool clip_set_used[clip_set_count] = {};

static SL_SnapshotSet* make_clip_set() {
	for (uint16_t index = 0; index < clip_set_count; ++index) {
		if (clip_set_used[index])
			continue;
		clip_set_used[index] = true;
		return new (clip_set_storage[index]) SL_SnapshotSet(clip_alloc, clip_free);
	}
	Warn_printf(F("Clips: all %u clip objects are in use\n"), static_cast<unsigned>(clip_set_count));
	return nullptr;
}

static void release_clip_set(SL_SnapshotSet* set) {
	if (set == nullptr)
		return;
	const unsigned char* byte = reinterpret_cast<const unsigned char*>(set);
	const unsigned char* first = clip_set_storage[0];
	size_t index = clip_set_count;
	if (byte >= first)
		index = static_cast<size_t>(byte - first) / sizeof(SL_SnapshotSet);
	if (
		index >= clip_set_count
		|| clip_set_storage[index] != byte
	) {
		Warn_printf(F("Clips: releasing a clip object that isn't one of ours (%p)\n"), static_cast<void*>(set));
		return;
	}
	set->~SL_SnapshotSet();
	clip_set_used[index] = false;
}

SL_SnapshotSet* session_snapshot_make() {
	return make_clip_set();
}

void session_snapshot_release(SL_SnapshotSet* set) {
	release_clip_set(set);
}

bool session_read_lines(const char* path, SessionLinesFunction on_lines, void* context, uint32_t* reading_us) {
	#ifdef ENABLE_SD
		const uint32_t reading_started = micros();
		FsFile file = SD.sdfs.open(path, O_RDONLY);
		if (!file)
			return false;
		const size_t size = static_cast<size_t>(file.fileSize());
		char* text = static_cast<char*>(clip_alloc(size + 1));
		if (text == nullptr) {
			file.close();
			return false;
		}
		const int got = file.read(text, size);
		file.close();
		if (got < 0) {
			clip_free(text);
			return false;
		}
		const size_t read = static_cast<size_t>(got);
		text[read] = '\0';

		size_t line_count = 1;
		for (size_t index = 0; index < read; ++index) {
			if (text[index] == '\n')
				++line_count;
		}
		const char** lines = static_cast<const char**>(clip_alloc(line_count * sizeof(const char*)));
		if (lines == nullptr) {
			clip_free(text);
			return false;
		}
		size_t found = 0;
		char* line = text;
		for (size_t index = 0; index <= read; ++index) {
			if (
				text[index] != '\n'
				&& text[index] != '\0'
			)
				continue;
			const bool end = text[index] == '\0';
			text[index] = '\0';
			if (
				index > 0
				&& text[index - 1] == '\r'
			)
				text[index - 1] = '\0';
			lines[found++] = line;
			line = text + index + 1;
			if (end)
				break;
		}
		if (reading_us != nullptr)
			*reading_us += micros() - reading_started;

		const bool ok = on_lines(lines, found, context);
		clip_free(lines);
		clip_free(text);
		return ok;
	#else
		(void)path;
		(void)on_lines;
		(void)context;
		(void)reading_us;
		return false;
	#endif
}

size_t session_clip_pool_used() {
	return clip_pool.bytes_used();
}

size_t session_clip_pool_size() {
	return clip_pool.size();
}

size_t session_clip_pool_largest_free() {
	return clip_pool.largest_free();
}

static size_t snapshot_bytes(const SL_SnapshotSet* snapshot) {
	if (snapshot == nullptr)
		return 0;
	size_t bytes = sizeof(SL_SnapshotSet);
	for (size_t index = 0; index < snapshot->count; ++index)
		bytes += sizeof(SL_SnapshotEntry) + snapshot->entries[index].size;
	return bytes;
}

// e.g. "clip 3 stored", under the lane's heading; one message, replaced by the next
static void flash_clip_message(uint8_t lane, const char* format, int row = 0) {
	static constexpr uint32_t clip_message_key = 0x434c4950u;	// "CLIP"
	char text[48];
	snprintf(text, sizeof(text), format, row + 1);
	flash_lane(lane, text, clip_message_key);
}

static BarDue clip_bar;

bool SessionClips::valid(uint8_t lane, int8_t row) {
	return lane < lane_count
		&& row >= 0
		&& row < row_count;
}

void SessionClips::press(uint8_t lane, int8_t row, bool shifted) {
	if (!valid(lane, row))
		return;
	if (session_lanes.behaviour(lane) == nullptr) {
		this->empty_lane_notice.post(lane);
		return;
	}
	if (lanes[lane].press(row, has_clip(lane, row), shifted) == ClipLane::PressResult::store)
		store_requests[lane] = row;
}

void SessionClips::held(uint8_t lane, int8_t row) {
	if (!valid(lane, row))
		return;
	lanes[lane].held(row);
}

void SessionClips::released(uint8_t lane, int8_t row, bool was_held) {
	if (!valid(lane, row))
		return;
	lanes[lane].released(row, was_held);
}

void SessionClips::stop(uint8_t lane) {
	if (lane >= lane_count)
		return;
	lanes[lane].stop();
}

void SessionClips::let_go(uint8_t lane) {
	if (lane >= lane_count)
		return;
	lanes[lane].let_go();
	lane_changed[lane] = false;
	let_go_requests[lane] = true;		// home is freed from loop()
}

void SessionClips::request_clear(uint8_t lane, int8_t row) {
	if (!valid(lane, row))
		return;
	clear_requests[lane] = row;
}

void SessionClips::launch_row(int8_t row) {
	if (
		row < 0
		|| row >= row_count
	)
		return;
	cancel_row();		// lanes waiting for an earlier scene, but with nothing in this row, carry on
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		if (
			has_clip(lane, row)
			&& session_lanes.behaviour(lane) != nullptr
		)
			lanes[lane].queue_with_scene(row);
	}
	scene_row = row;
}

void SessionClips::cancel_row() {
	for (uint8_t lane = 0; lane < lane_count; ++lane)
		lanes[lane].cancel_scene();
	scene_row = ClipLane::none;
}

void SessionClips::clear(uint8_t lane, int8_t row) {
	if (!valid(lane, row))
		return;
	if (clips[lane][row] == nullptr)
		return;
	const bool was_playing = lanes[lane].launched_row() == row;
	lanes[lane].cleared(row);
	release_clip_set(clips[lane][row]);
	clips[lane][row] = nullptr;
	if (was_playing) {
		drop_home(lane);
		lane_changed[lane] = false;
	}
}

bool SessionClips::has_clip(uint8_t lane, int8_t row) const {
	if (!valid(lane, row))
		return false;
	return clips[lane][row] != nullptr;
}

ClipPadState SessionClips::state(uint8_t lane, int8_t row) const {
	if (!valid(lane, row))
		return ClipPadState::empty;
	const ClipPadState pad = lanes[lane].state(row, has_clip(lane, row));
	if (
		pad == ClipPadState::playing
		&& lane_changed[lane]
	)
		return ClipPadState::playing_changed;
	return pad;
}

bool SessionClips::playing(uint8_t lane) const {
	if (lane >= lane_count)
		return false;
	return lanes[lane].launched_row() != ClipLane::none;
}

bool SessionClips::changed(uint8_t lane) const {
	if (lane >= lane_count)
		return false;
	return lane_changed[lane];
}

bool SessionClips::stop_queued(uint8_t lane) const {
	if (lane >= lane_count)
		return false;
	return lanes[lane].stop_queued();
}

const SL_SnapshotSet* SessionClips::snapshot(uint8_t lane, int8_t row) const {
	if (!valid(lane, row))
		return nullptr;
	return clips[lane][row];
}

uint16_t SessionClips::clip_count() const {
	uint16_t count = 0;
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		for (uint8_t row = 0; row < row_count; ++row) {
			if (clips[lane][row] != nullptr)
				++count;
		}
	}
	return count;
}

size_t SessionClips::bytes_used() const {
	size_t bytes = 0;
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		bytes += snapshot_bytes(homes[lane]);
		for (uint8_t row = 0; row < row_count; ++row)
			bytes += snapshot_bytes(clips[lane][row]);
	}
	return bytes;
}

size_t SessionClips::setting_count(uint8_t lane, int8_t row) const {
	if (!has_clip(lane, row))
		return 0;
	return clips[lane][row]->count;
}

void SessionClips::forget_lane(uint8_t lane) {
	for (uint8_t row = 0; row < row_count; ++row) {
		release_clip_set(clips[lane][row]);
		clips[lane][row] = nullptr;
	}
	drop_home(lane);
	lanes[lane].reset();
	store_requests[lane] = ClipLane::none;
	clear_requests[lane] = ClipLane::none;
	lane_changed[lane] = false;
}

void SessionClips::store(uint8_t lane, int8_t row) {
	if (session_lanes.behaviour(lane) == nullptr)
		return;
	if (!capture_into(lane, row)) {
		flash_clip_message(lane, "clip %i: couldn't store", row);
		return;
	}
	if (lanes[lane].launched_row() == row)
		lane_changed[lane] = false;		// Shift + the playing pad: the clip has the tweaks now
	flash_clip_message(lane, "clip %i stored", row);
}

// Copies the lane's settings now into a clip, replacing what was there.
bool SessionClips::capture_into(uint8_t lane, int8_t row) {
	DeviceBehaviourUltimateBase* behaviour = session_lanes.behaviour(lane);
	if (behaviour == nullptr)
		return false;
	SL_SnapshotSet* clip = make_clip_set();
	if (
		clip == nullptr
		|| !clip->capture_host(behaviour, clip_scope)
	) {
		release_clip_set(clip);
		Warn_printf(F("Clips: couldn't store %s clip %i (out of memory?)\n"), SessionLanes::lane_name(lane), row + 1);
		return false;
	}
	release_clip_set(clips[lane][row]);
	clips[lane][row] = clip;
	owners[lane] = behaviour;
	return true;
}

// Row 1 gets every lane's state as it is now. For a project that has no clips yet. The lanes sound
// like row 1 already, so it counts as playing (tweaks pulse it), and home is the same starting state,
// so Clip Stop goes back there too.
unsigned SessionClips::keep_starting_state() {
	unsigned kept = 0;
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		if (session_lanes.behaviour(lane) == nullptr)
			continue;
		if (!capture_into(lane, 0))
			continue;
		++kept;
		if (keep_home(lane))
			lanes[lane].playing_already(0);
	}
	return kept;
}

// After a project load, as if row 1 had been launched: clips are the source of truth for a lane's
// sound, the project's settings are the fallback. Each lane with a clip in row 1 takes it now, with
// the project's settings as home, so Clip Stop goes back to those.
unsigned SessionClips::launch_first_row() {
	unsigned launched = 0;
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		if (clips[lane][0] == nullptr)
			continue;
		const uint32_t home_started = micros();
		keep_home(lane);
		load_times.keeping_home += micros() - home_started;
		apply(lane, clips[lane][0]);
		lanes[lane].playing_already(0);
		lane_changed[lane] = false;
		++launched;
	}
	return launched;
}

bool SessionClips::keep_home(uint8_t lane) {
	drop_home(lane);
	DeviceBehaviourUltimateBase* behaviour = session_lanes.behaviour(lane);
	if (behaviour == nullptr)
		return false;
	SL_SnapshotSet* home = make_clip_set();
	if (
		home == nullptr
		|| !home->capture_host(behaviour, clip_scope)
	) {
		release_clip_set(home);
		Warn_printf(F("Clips: couldn't keep %s's settings for Clip Stop (out of memory?)\n"), SessionLanes::lane_name(lane));
		return false;
	}
	homes[lane] = home;
	return true;
}

// The behaviour unlocks for the apply, so a locked or frozen lane takes the clip, then locks again.
void SessionClips::apply(uint8_t lane, SL_SnapshotSet* clip) {
	if (clip == nullptr)
		return;
	DeviceBehaviourUltimateBase* behaviour = session_lanes.behaviour(lane);
	if (behaviour == nullptr)
		return;
	uint32_t started = micros();
	behaviour->begin_clip_launch();
	load_times.beginning += micros() - started;
	started = micros();
	if (!clip->apply_strict())
		Warn_printf(F("Clips: couldn't apply all of %s's clip\n"), SessionLanes::lane_name(lane));
	load_times.applying += micros() - started;
	started = micros();
	behaviour->end_clip_launch();
	load_times.ending += micros() - started;
}

void SessionClips::drop_home(uint8_t lane) {
	release_clip_set(homes[lane]);
	homes[lane] = nullptr;
}

void SessionClips::handle_bar(uint8_t lane, ClipLane::BarResult result) {
	switch (result) {
		case ClipLane::BarResult::launch_from_home:
			keep_home(lane);
			apply(lane, clips[lane][lanes[lane].launched_row()]);
			lane_changed[lane] = false;
			return;
		case ClipLane::BarResult::launch:
			apply(lane, clips[lane][lanes[lane].launched_row()]);
			lane_changed[lane] = false;
			return;
		case ClipLane::BarResult::go_home:
			apply(lane, homes[lane]);
			drop_home(lane);
			lane_changed[lane] = false;
			flash_clip_message(lane, "home");
			return;
		case ClipLane::BarResult::nothing:
			return;
	}
}

// A playing pad pulses once the lane no longer matches its clip. Only settings that a scene saves too
// are compared: a free lane's variation and Turing notes change by themselves.
void SessionClips::check_changed() {
	static constexpr uint32_t check_ms = 40;		// one lane at a time: each lane about 3 times a second
	const uint32_t now = millis();
	if (now - changed_checked_at < check_ms)
		return;
	changed_checked_at = now;
	const uint8_t lane = changed_check_lane;
	changed_check_lane = (lane + 1) % lane_count;

	const int8_t row = lanes[lane].launched_row();
	if (
		row == ClipLane::none
		|| clips[lane][row] == nullptr
	) {
		lane_changed[lane] = false;
		return;
	}
	lane_changed[lane] = !clips[lane][row]->matches_live(SL_SCOPE_SCENE);
}

// Does the lane have tweaks that are in neither its playing clip nor the project (home)?
bool SessionClips::unstored(uint8_t lane) const {
	const int8_t row = lanes[lane].launched_row();
	if (
		row == ClipLane::none
		|| clips[lane][row] == nullptr
	)
		return false;
	if (clips[lane][row]->matches_live(SL_SCOPE_SCENE))
		return false;
	return homes[lane] == nullptr
		|| !homes[lane]->matches_live(SL_SCOPE_SCENE);
}

uint8_t SessionClips::unstored_lane_count() const {
	uint8_t count = 0;
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		if (unstored(lane))
			++count;
	}
	return count;
}

uint8_t SessionClips::store_unstored() {
	uint8_t stored = 0;
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		if (!unstored(lane))
			continue;
		store(lane, lanes[lane].launched_row());
		++stored;
	}
	return stored;
}

uint8_t SessionClips::unstored_to_project() {
	uint8_t kept = 0;
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		if (!unstored(lane))
			continue;
		if (keep_home(lane))
			++kept;
	}
	return kept;
}

// Scene Launch's clips launch on the bar the arranger starts the section. If the main loop missed the
// tick before, they launch as soon as it sees the section has started. If the scene was cancelled or
// replaced some other way (menu), they're dropped.
void SessionClips::follow_scene() {
	#ifdef ENABLE_PROGRESSION
		if (scene_row == ClipLane::none)
			return;
		if (scene_queued() == scene_row)
			return;		// still waiting; loop() launches them when scene_starts_next_bar()
		if (scene_just_started(scene_row)) {
			for (uint8_t lane = 0; lane < lane_count; ++lane) {
				if (lanes[lane].waiting_for_scene())
					handle_bar(lane, lanes[lane].bar(false, true));
			}
		}
		cancel_row();
	#endif
}

void SessionClips::loop() {
	uint8_t empty_lane;
	if (this->empty_lane_notice.take(empty_lane))
		flash_clip_message(empty_lane, "nothing on this lane");

	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		// clips belong to the behaviour they were stored from
		DeviceBehaviourUltimateBase* behaviour = session_lanes.behaviour(lane);
		if (
			owners[lane] != nullptr
			&& owners[lane] != behaviour
		) {
			forget_lane(lane);
			owners[lane] = nullptr;
			flash_clip_message(lane, "clips cleared (new behaviour)");
		}

		// (a launch queued since then keeps a new home at the bar)
		if (let_go_requests[lane]) {
			let_go_requests[lane] = false;
			drop_home(lane);
		}

		if (clear_requests[lane] != ClipLane::none) {
			const int8_t row = clear_requests[lane];
			clear_requests[lane] = ClipLane::none;
			if (has_clip(lane, row)) {
				clear(lane, row);
				flash_clip_message(lane, "clip %i deleted", row);
			}
		}

		if (store_requests[lane] != ClipLane::none) {
			const int8_t row = store_requests[lane];
			store_requests[lane] = ClipLane::none;
			store(lane, row);
		}
	}

	check_changed();

	bool on_phrase = false;
	const bool bar_due = clip_bar.due(on_phrase);
	bool on_scene = false;
	#ifdef ENABLE_PROGRESSION
		if (
			bar_due
			&& scene_row != ClipLane::none
			&& scene_queued() == scene_row
		)
			on_scene = scene_starts_next_bar(on_phrase);
	#endif
	follow_scene();
	if (!bar_due)
		return;

	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		if (!lanes[lane].waiting())
			continue;
		handle_bar(lane, lanes[lane].bar(on_phrase, on_scene));
	}
	if (on_scene)
		scene_row = ClipLane::none;
}

// ---- saving with the project

#ifdef ENABLE_SD
	static constexpr const char* behaviour_header = "# behaviour=";

	static void clip_path(char* path, size_t size, int project_number, uint8_t lane, int8_t row) {
		snprintf(
			path,
			size,
			FILEPATH_CLIP_FORMAT,
			project_number,
			static_cast<unsigned>(lane + 1),
			static_cast<unsigned>(row + 1)
		);
	}

	// SdFat's files live on the stack: SD.open() would `new` one each time.
	static void write_clip_line(const char* line, void* context) {
		FsFile* file = static_cast<FsFile*>(context);
		file->print(line);
		file->print('\n');
	}

	using ClipFilesFound = bool[SessionClips::lane_count][SessionClips::row_count];

	static bool note_clip_file(const char* name, bool is_directory, void* context) {
		if (is_directory)
			return true;
		char lane_part[SD_LISTING_NAME_SIZE];
		strncpy(lane_part, name, sizeof(lane_part) - 1);
		lane_part[sizeof(lane_part) - 1] = '\0';
		char* dash = strchr(lane_part, '-');
		if (dash == nullptr)
			return true;
		*dash = '\0';
		const int lane = parse_numbered_name(lane_part, "lane", "");
		const int row = parse_numbered_name(dash + 1, "clip", ".txt");
		if (
			lane < 1
			|| lane > SessionClips::lane_count
			|| row < 1
			|| row > SessionClips::row_count
		)
			return true;
		(*static_cast<ClipFilesFound*>(context))[lane - 1][row - 1] = true;
		return true;
	}

	// Marks which "lane<L>-clip<C>.txt" files the project has. Lists the folder once, which is much
	// quicker than asking SD.exists() about all 80 names.
	static void find_clip_files(int project_number, ClipFilesFound& found) {
		char folder[MAX_FILEPATH];
		snprintf(folder, sizeof(folder), FILEPATH_CLIPS_FOLDER_FORMAT, project_number);
		sd_list_folder(folder, note_clip_file, &found);
	}
#endif

bool SessionClips::project_value(
	ISaveableSettingHost* owner,
	SaveableSettingBase* setting,
	char* out,
	size_t out_size
) const {
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		const SL_SnapshotSet* home = homes[lane];
		if (home == nullptr)
			continue;
		const SL_SnapshotEntry* entry = home->find(owner, setting);
		if (entry == nullptr)
			continue;
		const SL_SnapshotValue value{entry->bytes, entry->size, entry->size};
		return setting->snapshot_text(value, out, out_size);
	}
	return false;
}

bool SessionClips::lane_has_clips_to_save(uint8_t lane) const {
	if (owners[lane] == nullptr)
		return false;
	for (int8_t row = 0; row < row_count; ++row) {
		if (clips[lane][row] != nullptr)
			return true;
	}
	return false;
}

#ifdef ENABLE_SD
	static bool lane_has_files(const ClipFilesFound& found, uint8_t lane) {
		for (int8_t row = 0; row < SessionClips::row_count; ++row) {
			if (found[lane][row])
				return true;
		}
		return false;
	}
#endif

// Before a save writes the clips: the parked lanes' clips stay in the project. By now the save has
// moved the project's clips into project<N>/previous (project_backup.h), so they're copied back from
// there; a project saved for the first time still has them in place. A parked lane that this save
// writes other clips to gets them on a free lane instead (one with nothing to save and no files).
// Saving to another number (Save new) copies them there. With no free lane left, they're lost, and
// it says so.
void SessionClips::keep_parked_clips(int project_number, bool (&found)[lane_count][row_count]) {
	#ifdef ENABLE_SD
		if (parked_project < 0)
			return;
		// where the parked project's clip files are now
		ClipFilesFound in_place = {};
		ClipFilesFound in_previous = {};
		find_clip_files(parked_project, in_place);
		char previous_folder[MAX_FILEPATH];
		previous_version_path(previous_folder, sizeof(previous_folder), parked_project, "clips");
		sd_list_folder(previous_folder, note_clip_file, &in_previous);
		const bool same_project = project_number == parked_project;

		bool kept[lane_count] = {};
		const char* kept_labels[lane_count] = {};
		for (uint8_t lane = 0; lane < lane_count; ++lane) {
			if (!parked[lane])
				continue;
			int8_t to = static_cast<int8_t>(lane);
			if (
				lane_has_clips_to_save(lane)
				|| !same_project
			) {
				to = -1;
				for (uint8_t free = 0; free < lane_count; ++free) {
					if (
						lane_has_clips_to_save(free)
						|| lane_has_files(found, free)
						|| kept[free]
						|| (same_project && parked[free])
					)
						continue;
					to = static_cast<int8_t>(free);
					break;
				}
			}
			if (to < 0) {
				Warn_printf(
					F("Clips: no free lane to keep %s's clips (from %s), so they're lost\n"),
					parked_labels[lane],
					SessionLanes::lane_name(lane)
				);
				continue;
			}
			kept[to] = true;
			kept_labels[to] = parked_labels[lane];
			for (int8_t row = 0; row < row_count; ++row) {
				char from_path[MAX_FILEPATH];
				char to_path[MAX_FILEPATH];
				clip_path(to_path, sizeof(to_path), project_number, static_cast<uint8_t>(to), row);
				bool done = false;
				if (in_place[lane][row]) {
					clip_path(from_path, sizeof(from_path), parked_project, lane, row);
					if (strcmp(from_path, to_path) == 0)
						continue;		// already where it's kept
					if (same_project)
						done = SD.sdfs.rename(from_path, to_path);
					else
						done = copy_sd_file(from_path, to_path);
				}
				else if (in_previous[lane][row]) {
					char name[MAX_FILEPATH];
					// as FILEPATH_CLIP_FORMAT, inside the previous version
					snprintf(name, sizeof(name), "clips/lane%u-clip%u.txt", static_cast<unsigned>(lane + 1), static_cast<unsigned>(row + 1));
					previous_version_path(from_path, sizeof(from_path), parked_project, name);
					done = copy_sd_file(from_path, to_path);
				}
				else {
					continue;
				}
				if (!done) {
					Warn_printf(F("Clips: couldn't keep %s as %s\n"), from_path, to_path);
					continue;
				}
				found[to][row] = true;
				if (
					same_project
					&& in_place[lane][row]
				)
					found[lane][row] = false;
			}
			Serial_printf(
				F("Clips: kept %s's clips (not on a lane) on %s\n"),
				kept_labels[to],
				SessionLanes::lane_name(static_cast<uint8_t>(to))
			);
		}
		memcpy(parked, kept, sizeof(parked));
		memcpy(parked_labels, kept_labels, sizeof(parked_labels));
		parked_project = project_number;
	#else
		(void)project_number;
		(void)found;
	#endif
}

bool SessionClips::save(int project_number) {
	#ifdef ENABLE_SD
		storage::make_project_folders(project_number);
		ClipFilesFound found = {};
		find_clip_files(project_number, found);
		keep_parked_clips(project_number, found);
		bool ok = true;
		unsigned saved = 0;
		for (uint8_t lane = 0; lane < lane_count; ++lane) {
			for (int8_t row = 0; row < row_count; ++row) {
				char path[MAX_FILEPATH];
				clip_path(path, sizeof(path), project_number, lane, row);
				const SL_SnapshotSet* clip = clips[lane][row];
				DeviceBehaviourUltimateBase* behaviour = owners[lane];
				if (
					clip == nullptr
					|| behaviour == nullptr
				) {
					if (
						found[lane][row]
						&& !parked[lane]
					)
						SD.sdfs.remove(path);
					continue;
				}
				FsFile file = SD.sdfs.open(path, O_WRONLY | O_CREAT | O_TRUNC);
				if (!file) {
					Warn_printf(F("Clips: couldn't write %s\n"), path);
					ok = false;
					continue;
				}
				// a clip only loads back onto the same behaviour
				file.print(behaviour_header);
				file.print(behaviour->get_label());
				file.print('\n');
				if (!clip->write_lines(behaviour, write_clip_line, &file)) {
					Warn_printf(F("Clips: some of %s couldn't be written\n"), path);
					ok = false;
				}
				file.close();
				++saved;
			}
		}
		Serial_printf(F("Clips: saved %u with project %i\n"), saved, project_number);
		return ok;
	#else
		(void)project_number;
		return true;
	#endif
}

// ---- loading: the clips are prepared first (staged) without touching what's playing, then
// switched in. load() does both at once; a switch at the phrase prepares during the phrase before.

void SessionClips::load(int project_number) {
	stage_begin(project_number);
	while (stage_step()) {
	}
	stage_commit();
}

void SessionClips::stage_begin(int project_number) {
	stage_cancel();
	load_times = ClipLoadTimes();
	load_times.allocations_before = clip_allocations;
	load_times.frees_before = clip_frees;
	staging = true;
	stage_project = project_number;
	stage_lane = 0;
	stage_row = 0;
	stage_loaded = 0;
	memset(stage_found, 0, sizeof(stage_found));
	#ifdef ENABLE_SD
		const uint32_t finding_started = micros();
		find_clip_files(project_number, stage_found);
		load_times.finding = micros() - finding_started;
	#endif
}

bool SessionClips::stage_step() {
	if (!staging)
		return false;
	while (stage_lane < lane_count) {
		const uint8_t lane = stage_lane;
		const int8_t row = stage_row;
		++stage_row;
		if (stage_row >= row_count) {
			stage_row = 0;
			++stage_lane;
		}
		if (!stage_found[lane][row])
			continue;
		#ifdef ENABLE_SD
			char path[MAX_FILEPATH];
			clip_path(path, sizeof(path), stage_project, lane, row);
			if (stage_clip(lane, row, path))
				++stage_loaded;
		#endif
		return true;
	}
	return false;
}

// Where the clips saved on a lane go when they're switched in: the lane that has their behaviour now,
// or -1 (not loaded) if no lane has it, or that lane already has clips from this song.
int8_t SessionClips::lane_for_staged_clips(uint8_t saved_lane, DeviceBehaviourUltimateBase* owner) {
	if (owner == nullptr)
		return -1;
	const int8_t target = session_lanes.lane_of(owner);
	if (target < 0) {
		Warn_printf(
			F("Clips: %s's clips are for %s, which isn't on a lane, so not loaded\n"),
			SessionLanes::lane_name(saved_lane),
			owner->get_label()
		);
		return -1;
	}
	if (owners[target] != nullptr) {
		Warn_printf(
			F("Clips: %s's clips are for %s, but %s already has its clips, so not loaded\n"),
			SessionLanes::lane_name(saved_lane),
			owner->get_label(),
			SessionLanes::lane_name(target)
		);
		return -1;
	}
	if (target != saved_lane)
		Serial_printf(
			F("Clips: %s's clips are for %s, which is on %s now, so they go there\n"),
			SessionLanes::lane_name(saved_lane),
			owner->get_label(),
			SessionLanes::lane_name(target)
		);
	return target;
}

// The switch: quick, as it can run on the last tick of a phrase. Call it straight after the new
// project's settings are applied, in the same pass of the main loop, so the lanes have their new
// behaviours (loop() would otherwise see them change and clear the clips).
void SessionClips::stage_commit() {
	if (!staging)
		return;
	while (stage_step()) {
	}
	staging = false;
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		forget_lane(lane);
		owners[lane] = nullptr;
	}
	scene_row = ClipLane::none;

	// a lane's clips only go onto the behaviour they were stored from, on whichever lane it's on now:
	// the lanes are the same for every song, so a song saved with other lanes has its clips moved
	unsigned loaded = 0;
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		DeviceBehaviourUltimateBase* staged_owner = staged_owners[lane];
		staged_owners[lane] = nullptr;
		const int8_t target = lane_for_staged_clips(lane, staged_owner);
		bool had_files = false;
		for (uint8_t row = 0; row < row_count; ++row)
			had_files = had_files || stage_found[lane][row];
		parked[lane] = had_files && target < 0;
		parked_labels[lane] = "another behaviour";
		if (staged_owner != nullptr)
			parked_labels[lane] = staged_owner->get_label();
		for (uint8_t row = 0; row < row_count; ++row) {
			SL_SnapshotSet* clip = staged[lane][row];
			staged[lane][row] = nullptr;
			if (clip == nullptr)
				continue;
			if (target < 0) {
				release_clip_set(clip);
				continue;
			}
			clips[target][row] = clip;
			++loaded;
		}
		if (target >= 0)
			owners[target] = staged_owner;
	}

	parked_project = stage_project;
	Serial_printf(F("Clips: loaded %u with project %i\n"), loaded, stage_project);
	const uint32_t launching_started = micros();
	if (loaded > 0) {
		const unsigned launched = launch_first_row();
		load_times.launching = micros() - launching_started;
		Serial_printf(F("Clips: row 1 launched on %u lanes\n"), launched);
	} else {
		const unsigned kept = keep_starting_state();
		load_times.launching = micros() - launching_started;
		Serial_printf(F("Clips: none saved, so row 1 has the starting state of %u lanes\n"), kept);
	}
	print_load_times();
}

void SessionClips::stage_cancel() {
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		for (uint8_t row = 0; row < row_count; ++row) {
			release_clip_set(staged[lane][row]);
			staged[lane][row] = nullptr;
		}
		staged_owners[lane] = nullptr;
	}
	staging = false;
}

void SessionClips::print_load_times() {
	Serial_printf(
		F("Clips load times (us): finding %lu, reading %lu, building %lu, launching %lu\n"),
		static_cast<unsigned long>(load_times.finding),
		static_cast<unsigned long>(load_times.reading),
		static_cast<unsigned long>(load_times.building),
		static_cast<unsigned long>(load_times.launching)
	);
	Serial_printf(
		F("  launching: home %lu, begin %lu, apply %lu, end %lu\n"),
		static_cast<unsigned long>(load_times.keeping_home),
		static_cast<unsigned long>(load_times.beginning),
		static_cast<unsigned long>(load_times.applying),
		static_cast<unsigned long>(load_times.ending)
	);
	Serial_printf(
		F("  clip pool: %lu pieces taken, %lu given back (no heap)\n"),
		static_cast<unsigned long>(clip_allocations - load_times.allocations_before),
		static_cast<unsigned long>(clip_frees - load_times.frees_before)
	);
}

// Reads a clip file, splits it into lines in place, and builds the clip from them into the staged
// clips, without touching anything live. The behaviour comes from the file's header line, as the
// lane's behaviour may only change at the switch.
struct StageClipContext {
	SessionClips* clips;
	uint8_t lane;
	int8_t row;
	const char* path;
};

bool SessionClips::stage_clip(uint8_t lane, int8_t row, const char* path) {
	StageClipContext context = {this, lane, row, path};
	return session_read_lines(
		path,
		[](const char** lines, size_t line_count, void* pointer) -> bool {
			StageClipContext* context = static_cast<StageClipContext*>(pointer);
			return context->clips->stage_lines(context->lane, context->row, context->path, lines, line_count);
		},
		&context,
		&load_times.reading
	);
}

bool SessionClips::stage_lines(uint8_t lane, int8_t row, const char* path, const char** lines, size_t line_count) {
	#ifndef ENABLE_SD
		(void)lane;
		(void)row;
		(void)path;
		(void)lines;
		(void)line_count;
		return false;
	#else
	const size_t header_length = strlen(behaviour_header);
	if (
		line_count == 0
		|| strncmp(lines[0], behaviour_header, header_length) != 0
	) {
		Warn_printf(F("Clips: %s has no behaviour line, not loaded\n"), path);
		return false;
	}
	const char* label = lines[0] + header_length;
	const int8_t candidate_index = session_lanes.find_candidate(label);
	const LaneCandidate* candidate = nullptr;
	if (candidate_index != SessionLanes::no_candidate)
		candidate = session_lanes.candidate(static_cast<uint8_t>(candidate_index));
	if (candidate == nullptr) {
		Warn_printf(F("Clips: %s is for %s, which can't go on a lane, not loaded\n"), path, label);
		return false;
	}
	DeviceBehaviourUltimateBase* behaviour = candidate->behaviour;
	if (
		staged_owners[lane] != nullptr
		&& staged_owners[lane] != behaviour
	) {
		Warn_printf(F("Clips: %s is for %s, not this lane's other clips' behaviour, not loaded\n"), path, label);
		return false;
	}

	SL_SnapshotSet* clip = make_clip_set();
	size_t skipped = 0;
	const uint32_t building_started = micros();
	bool built = false;
	if (clip != nullptr)
		built = clip->capture_text(behaviour, lines, line_count, clip_scope, &skipped);
	load_times.building += micros() - building_started;
	if (
		!built
		|| clip->count == 0
	) {
		Warn_printf(F("Clips: couldn't read %s\n"), path);
		release_clip_set(clip);
		return false;
	}
	if (skipped > 0)
		Warn_printf(F("Clips: %s: %u settings not found, skipped\n"), path, static_cast<unsigned>(skipped));
	release_clip_set(staged[lane][row]);
	staged[lane][row] = clip;
	staged_owners[lane] = behaviour;
	return true;
	#endif
}

void session_clips_saving_project(bool saving) {
	if (!saving) {
		sl_set_save_value(nullptr);
		return;
	}
	sl_set_save_value(
		[](ISaveableSettingHost* owner, SaveableSettingBase* setting, char* out, size_t out_size) -> bool {
			#ifdef ENABLE_PROGRESSION
				if (
					behaviour_progression != nullptr
					&& behaviour_progression->is_playing_chord(owner, setting->label)
				)
					return true;		// nothing written: left out of the file
			#endif
			return session_clips.project_value(owner, setting, out, out_size);
		}
	);
}

bool session_clips_save(int project_number) {
	return session_clips.save(project_number);
}

void session_clips_load(int project_number) {
	session_clips.load(project_number);
}

void session_clips_stage_begin(int project_number) {
	session_clips.stage_begin(project_number);
}

bool session_clips_stage_step() {
	return session_clips.stage_step();
}

void session_clips_stage_commit() {
	session_clips.stage_commit();
}

void session_clips_stage_cancel() {
	session_clips.stage_cancel();
}

bool session_clips_staging() {
	return session_clips.staging_now();
}

uint8_t session_clips_unstored_lane_count() {
	return session_clips.unstored_lane_count();
}

uint8_t session_clips_store_unstored() {
	return session_clips.store_unstored();
}

uint8_t session_clips_unstored_to_project() {
	return session_clips.unstored_to_project();
}

#endif
