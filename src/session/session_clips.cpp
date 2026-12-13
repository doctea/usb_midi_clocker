#include "session/session_clips.h"

#ifdef ENABLE_SESSION

#include <Arduino.h>
#include <string.h>
#include <shared_debug.h>
#include "bpm.h"
#include "session/bar_due.h"
#include "saveloadlib.h"
#include "behaviours/behaviour_base.h"
#include "session/session_flash.h"
#ifdef ENABLE_PROGRESSION
	#include "session/session_scenes.h"
#endif
#include "storage.h"

SessionClips session_clips;

// What a clip holds: the lane's settings tagged SL_SCOPE_CLIP, i.e. its sound and its variation (a
// Euclidean lane's "Variation", a Turing pattern's notes). Settings a clip must not change (lock and
// freeze, modulation slots, parameter ranges, wiring) are saved per scene without that tag.
// "clips scope <lane>" lists them.
static constexpr sl_scope_t clip_scope = SL_SCOPE_CLIP;

// Clips can add up, so they go in PSRAM when the board has it (extmem_malloc falls back to RAM).
static void* clip_alloc(size_t size) {
	#if defined(ARDUINO_TEENSY41)
		return extmem_malloc(size);
	#else
		return malloc(size);
	#endif
}

static void clip_free(void* memory) {
	#if defined(ARDUINO_TEENSY41)
		extmem_free(memory);
	#else
		free(memory);
	#endif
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
	delete clips[lane][row];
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
		delete clips[lane][row];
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
	SL_SnapshotSet* clip = new SL_SnapshotSet(clip_alloc, clip_free);
	if (!clip->capture_host(behaviour, clip_scope)) {
		delete clip;
		Warn_printf(F("Clips: couldn't store %s clip %i (out of memory?)\n"), SessionLanes::lane_name(lane), row + 1);
		return false;
	}
	delete clips[lane][row];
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

bool SessionClips::keep_home(uint8_t lane) {
	drop_home(lane);
	DeviceBehaviourUltimateBase* behaviour = session_lanes.behaviour(lane);
	if (behaviour == nullptr)
		return false;
	SL_SnapshotSet* home = new SL_SnapshotSet(clip_alloc, clip_free);
	if (!home->capture_host(behaviour, clip_scope)) {
		delete home;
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
	behaviour->begin_clip_launch();
	if (!clip->apply_strict())
		Warn_printf(F("Clips: couldn't apply all of %s's clip\n"), SessionLanes::lane_name(lane));
	behaviour->end_clip_launch();
}

void SessionClips::drop_home(uint8_t lane) {
	delete homes[lane];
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

	static void write_clip_line(const char* line, void* context) {
		File* file = static_cast<File*>(context);
		file->print(line);
		file->print('\n');
	}
#endif

bool SessionClips::save(int project_number) {
	#ifdef ENABLE_SD
		storage::make_project_folders(project_number);
		bool ok = true;
		unsigned saved = 0;
		for (uint8_t lane = 0; lane < lane_count; ++lane) {
			for (int8_t row = 0; row < row_count; ++row) {
				char path[MAX_FILEPATH];
				clip_path(path, sizeof(path), project_number, lane, row);
				if (SD.exists(path))
					SD.remove(path);
				const SL_SnapshotSet* clip = clips[lane][row];
				DeviceBehaviourUltimateBase* behaviour = owners[lane];
				if (
					clip == nullptr
					|| behaviour == nullptr
				)
					continue;
				File file = SD.open(path, FILE_WRITE);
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

void SessionClips::load(int project_number) {
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		forget_lane(lane);
		owners[lane] = nullptr;
	}
	scene_row = ClipLane::none;
	#ifdef ENABLE_SD
		unsigned loaded = 0;
		for (uint8_t lane = 0; lane < lane_count; ++lane) {
			if (session_lanes.behaviour(lane) == nullptr)
				continue;
			for (int8_t row = 0; row < row_count; ++row) {
				char path[MAX_FILEPATH];
				clip_path(path, sizeof(path), project_number, lane, row);
				if (!SD.exists(path))
					continue;
				if (load_clip(lane, row, path))
					++loaded;
			}
		}
		Serial_printf(F("Clips: loaded %u with project %i\n"), loaded, project_number);
		if (loaded > 0)
			return;
	#else
		(void)project_number;
	#endif
	const unsigned kept = keep_starting_state();
	Serial_printf(F("Clips: none saved, so row 1 has the starting state of %u lanes\n"), kept);
}

// Reads the whole file, splits it into lines in place, and builds the clip from them without
// touching the lane's live settings.
bool SessionClips::load_clip(uint8_t lane, int8_t row, const char* path) {
	#ifdef ENABLE_SD
		DeviceBehaviourUltimateBase* behaviour = session_lanes.behaviour(lane);
		if (behaviour == nullptr)
			return false;
		File file = SD.open(path, FILE_READ);
		if (!file)
			return false;
		const size_t size = file.size();
		char* text = static_cast<char*>(clip_alloc(size + 1));
		if (text == nullptr) {
			file.close();
			return false;
		}
		const size_t read = file.read(text, size);
		file.close();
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

		bool ok = false;
		const size_t header_length = strlen(behaviour_header);
		if (
			found == 0
			|| strncmp(lines[0], behaviour_header, header_length) != 0
			|| strcmp(lines[0] + header_length, behaviour->get_label()) != 0
		) {
			Warn_printf(F("Clips: %s is for another behaviour, not loaded\n"), path);
		} else {
			SL_SnapshotSet* clip = new SL_SnapshotSet(clip_alloc, clip_free);
			size_t skipped = 0;
			if (
				clip->capture_text(behaviour, lines, found, clip_scope, &skipped)
				&& clip->count > 0
			) {
				if (skipped > 0)
					Warn_printf(F("Clips: %s: %u settings not found, skipped\n"), path, static_cast<unsigned>(skipped));
				delete clips[lane][row];
				clips[lane][row] = clip;
				owners[lane] = behaviour;
				ok = true;
			} else {
				Warn_printf(F("Clips: couldn't read %s\n"), path);
				delete clip;
			}
		}
		clip_free(lines);
		clip_free(text);
		return ok;
	#else
		(void)lane;
		(void)row;
		(void)path;
		return false;
	#endif
}

bool session_clips_save(int project_number) {
	return session_clips.save(project_number);
}

void session_clips_load(int project_number) {
	session_clips.load(project_number);
}

#endif
