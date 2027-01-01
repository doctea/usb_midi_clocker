#include "session/session_scene_context.h"

#ifdef SESSION_SCENE_CONTEXTS

#include <Arduino.h>
#include <string.h>
#include <shared_debug.h>
#include "saveloadlib.h"
#include "transport_state.h"
#include "session/session_clips.h"		// the pool's snapshot objects and session_read_lines
#include "session/session_scenes.h"
#include "session/modulation_merge.h"
#include "storage.h"
#ifdef ENABLE_SD
	#include <SD.h>
#endif

// One object each, from the clips' fixed set: the project's modulation (every setting), each scene's
// (only what differs from the project's), and three to work in.
static SL_SnapshotSet* project_modulation = nullptr;
static SL_SnapshotSet* scene_modulation[NUM_SONG_SECTIONS] = {};
static SL_SnapshotSet* work_live = nullptr;
static SL_SnapshotSet* work_changed = nullptr;
static SL_SnapshotSet* work_moves = nullptr;

static bool have_project_modulation = false;
static int8_t applied = -1;

// The scenes whose modulation is on top of the project's now, a bit each: the playing one, and with
// Record lit the ones before it too. Saving the project leaves out what they changed.
static uint16_t scenes_on_top = 0;
static_assert(NUM_SONG_SECTIONS <= 16, "scenes_on_top needs a bit for each scene");

// From the controllers' callbacks
static volatile int8_t requested_store = -1;
static volatile int8_t requested_clear = -1;
// From the clock interrupt
static volatile int8_t launched_section = -1;

// Whether live modulation differs from what's stored: checked a few settings per loop
static constexpr size_t check_per_loop = 8;
static size_t check_index = 0;
static bool check_found_difference = false;
static bool unstored = false;

static constexpr sl_scope_t modulation_scope = SL_SCOPE_SCENE;

// A parameter's modulation: its slots, and the range they move it within.
static bool is_modulation(SaveableSettingBase* setting, void*) {
	return strcmp(setting->label, "modslots") == 0
		|| strcmp(setting->label, "range_minimum") == 0
		|| strcmp(setting->label, "range_maximum") == 0;
}

static bool matches_live(const SL_SnapshotEntry& entry) {
	const SL_SnapshotValue value{entry.bytes, entry.size, entry.size};
	return entry.setting->snapshot_matches(value);
}

static bool set_has_live_value(const SL_SnapshotSet* set, const SaveableSettingBase* setting) {
	for (size_t index = 0; index < set->count; ++index) {
		if (set->entries[index].setting == setting)
			return matches_live(set->entries[index]);
	}
	return false;
}

static uint16_t scene_bit(int8_t section) {
	if (!scene_valid(section))
		return 0;
	return static_cast<uint16_t>(1u << section);
}

// Is its value what a scene put there, and not tweaked since?
static bool is_modulation_on_top(SaveableSettingBase* setting, void*) {
	if (!is_modulation(setting, nullptr))
		return false;
	for (uint8_t section = 0; section < NUM_SONG_SECTIONS; ++section) {
		if (
			(scenes_on_top & scene_bit(section))
			&& set_has_live_value(scene_modulation[section], setting)
		)
			return true;
	}
	return false;
}

static bool is_modulation_not_on_top(SaveableSettingBase* setting, void*) {
	return is_modulation(setting, nullptr)
		&& !is_modulation_on_top(setting, nullptr);
}

static bool objects_ready() {
	if (project_modulation != nullptr)
		return true;
	project_modulation = session_snapshot_make();
	for (uint8_t section = 0; section < NUM_SONG_SECTIONS; ++section)
		scene_modulation[section] = session_snapshot_make();
	work_live = session_snapshot_make();
	work_changed = session_snapshot_make();
	work_moves = session_snapshot_make();
	bool ok = project_modulation != nullptr
		&& work_live != nullptr
		&& work_changed != nullptr
		&& work_moves != nullptr;
	for (uint8_t section = 0; section < NUM_SONG_SECTIONS; ++section) {
		if (scene_modulation[section] == nullptr)
			ok = false;
	}
	if (ok)
		return true;
	Warn_printf(F("Scene modulation: not enough snapshot objects\n"));
	session_snapshot_release(project_modulation);
	project_modulation = nullptr;
	for (uint8_t section = 0; section < NUM_SONG_SECTIONS; ++section) {
		session_snapshot_release(scene_modulation[section]);
		scene_modulation[section] = nullptr;
	}
	session_snapshot_release(work_live);
	session_snapshot_release(work_changed);
	session_snapshot_release(work_moves);
	work_live = nullptr;
	work_changed = nullptr;
	work_moves = nullptr;
	return false;
}

static void restart_check(bool now_stored) {
	check_index = 0;
	check_found_difference = false;
	if (now_stored)
		unstored = false;
}

static bool capture_live(SL_SnapshotSet* set) {
	return set->capture_host(SL_ROOT, modulation_scope, is_modulation);
}

static bool take_project_modulation_from_live() {
	have_project_modulation = capture_live(project_modulation);
	return have_project_modulation;
}

static const SL_SnapshotSet* scene_set(int8_t section) {
	if (!scene_valid(section))
		return nullptr;
	return scene_modulation[section];
}

// Modulation for a new scene: back to the project's first (unless Record is lit), then the scene's.
static void apply_scene(int8_t next) {
	const uint32_t started = micros();
	SL_SnapshotSet* incoming = nullptr;
	if (scene_valid(next))
		incoming = scene_modulation[next];

	size_t moved = 0;
	bool ok = true;
	if (transport_state.record_enabled) {
		if (incoming != nullptr) {
			moved = incoming->count;
			ok = incoming->apply_strict();
		}
	} else {
		// everything that differs from the project's goes back, and the scene's comes in
		ok = work_changed->capture_changed(*project_modulation)
			&& work_moves->replace_with_transition(*project_modulation, work_changed, incoming)
			&& work_moves->apply_strict();
		moved = work_moves->count;
		work_changed->clear();
		work_moves->clear();
	}
	applied = next;
	if (!transport_state.record_enabled)
		scenes_on_top = 0;
	scenes_on_top |= scene_bit(next);
	restart_check(!transport_state.record_enabled);
	Serial_printf(
		F("Scene modulation: %s, %u settings set%s in %lu us%s\n"),
		scene_name(next),
		static_cast<unsigned>(moved),
		transport_state.record_enabled ? " (Record lit: the rest kept)" : "",
		static_cast<unsigned long>(micros() - started),
		ok ? "" : " - FAILED"
	);
}

static void check_step() {
	if (project_modulation->count == 0)
		return;
	const SL_SnapshotSet* scene = scene_set(applied);
	for (size_t step = 0; step < check_per_loop; ++step) {
		if (check_index >= project_modulation->count) {
			unstored = check_found_difference;
			check_index = 0;
			check_found_difference = false;
			return;
		}
		const SL_SnapshotEntry* expected = &project_modulation->entries[check_index++];
		if (scene != nullptr) {
			const SL_SnapshotEntry* overridden = scene->find(expected->owner, expected->setting);
			if (overridden != nullptr)
				expected = overridden;
		}
		if (!matches_live(*expected))
			check_found_difference = true;
	}
}

#ifdef ENABLE_SCREEN
	static void flash_scene_modulation(int8_t section, const char* what) {
		static constexpr uint32_t message_key = 0x4d4f4453u;	// "MODS"
		char text[MENU_FLASH_TEXT_MAX];
		snprintf(text, sizeof(text), "%s\n%s", scene_name(section), what);
		flash_scenes(text, message_key);
	}
#endif

void session_scene_launched(int8_t section) {
	launched_section = section;
}

void session_scene_request_store(int8_t section) {
	requested_store = section;
}

void session_scene_request_clear(int8_t section) {
	requested_clear = section;
}

bool session_scene_store(int8_t section) {
	if (
		!scene_valid(section)
		|| !objects_ready()
	)
		return false;
	if (!have_project_modulation)
		take_project_modulation_from_live();
	const bool ok = scene_modulation[section]->capture_changed(*project_modulation);
	if (section == applied)
		restart_check(true);
	else
		restart_check(false);
	Serial_printf(
		F("Scene modulation: %s stored, %u settings differ from the project%s\n"),
		scene_name(section),
		static_cast<unsigned>(scene_modulation[section]->count),
		ok ? "" : " - FAILED (out of clip memory?)"
	);
	#ifdef ENABLE_SCREEN
		char what[32];
		if (ok)
			snprintf(what, sizeof(what), "modulation stored (%u)", static_cast<unsigned>(scene_modulation[section]->count));
		else
			snprintf(what, sizeof(what), "couldn't store");
		flash_scene_modulation(section, what);
	#endif
	return ok;
}

bool session_scene_clear(int8_t section) {
	if (
		!scene_valid(section)
		|| !objects_ready()
	)
		return false;
	scene_modulation[section]->clear();
	restart_check(false);
	Serial_printf(F("Scene modulation: %s cleared\n"), scene_name(section));
	#ifdef ENABLE_SCREEN
		flash_scene_modulation(section, "modulation cleared");
	#endif
	return true;
}

size_t session_scene_setting_count(int8_t section) {
	const SL_SnapshotSet* scene = scene_set(section);
	if (scene == nullptr)
		return 0;
	return scene->count;
}

bool session_scene_unstored() {
	return unstored;
}

uint16_t session_scene_tweak_count() {
	if (
		!objects_ready()
		|| !have_project_modulation
	)
		return 0;
	uint16_t count = 0;
	for (size_t index = 0; index < project_modulation->count; ++index) {
		const SL_SnapshotEntry& entry = project_modulation->entries[index];
		if (
			!matches_live(entry)
			&& !is_modulation_on_top(entry.setting, nullptr)
		)
			++count;
	}
	return count;
}

int8_t session_scene_applied() {
	return applied;
}

static void print_info_line(const char* line, void*) {
	Serial_printf(F("    %s\n"), line);
}

void session_scene_print_info(int8_t section) {
	if (!objects_ready())
		return;
	Serial_printf(
		F("Scene modulation: project has %u settings%s; applied: %s; Record %s; %s\n"),
		static_cast<unsigned>(project_modulation->count),
		have_project_modulation ? "" : " (not taken yet)",
		scene_name(applied),
		transport_state.record_enabled ? "lit (scene changes keep the rest)" : "off (scene changes reset to the project's)",
		unstored ? "playing differs from stored" : "playing matches stored"
	);
	if (!scene_valid(section)) {
		for (uint8_t index = 0; index < NUM_SONG_SECTIONS; ++index) {
			Serial_printf(
				F("  %2u %s: %u settings\n"),
				static_cast<unsigned>(index + 1),
				scene_name(index),
				static_cast<unsigned>(scene_modulation[index]->count)
			);
		}
		return;
	}
	Serial_printf(
		F("  %s changes %u settings:\n"),
		scene_name(section),
		static_cast<unsigned>(scene_modulation[section]->count)
	);
	scene_modulation[section]->write_lines(SL_ROOT, print_info_line, nullptr);
}

void session_scene_context_loop() {
	if (
		arranger == nullptr
		|| SL_ROOT == nullptr
		|| !objects_ready()
	)
		return;
	if (!have_project_modulation) {
		// no project loaded yet: what's playing is the project's
		take_project_modulation_from_live();
		applied = scene_current();
		scenes_on_top = scene_bit(applied);
		restart_check(true);
		return;
	}

	const int8_t store = requested_store;
	if (store >= 0) {
		requested_store = -1;
		session_scene_store(store);
	}
	const int8_t clear = requested_clear;
	if (clear >= 0) {
		requested_clear = -1;
		session_scene_clear(clear);
	}

	// read before scene_current(): the interrupt sets this after the section has changed
	const int8_t launched = launched_section;
	if (launched >= 0)
		launched_section = -1;
	const int8_t current = scene_current();
	const bool relaunched = launched == current
		&& launched >= 0
		&& !transport_state.record_enabled;
	if (
		current != applied
		|| relaunched
	)
		apply_scene(current);

	check_step();
}

#ifdef ENABLE_SD
	static void write_line(const char* line, void* context) {
		FsFile* file = static_cast<FsFile*>(context);
		file->print(line);
		file->print('\n');
	}

	static bool write_set(const char* path, const SL_SnapshotSet* set) {
		FsFile file = SD.sdfs.open(path, O_WRONLY | O_CREAT | O_TRUNC);
		if (!file) {
			Warn_printf(F("Scene modulation: couldn't write %s\n"), path);
			return false;
		}
		const bool ok = set->write_lines(SL_ROOT, write_line, &file);
		file.close();
		return ok;
	}

	struct ReadSetContext {
		SL_SnapshotSet* set;
		size_t skipped;
	};

	static bool read_set(const char* path, SL_SnapshotSet* set) {
		ReadSetContext context = {set, 0};
		set->clear();
		if (!SD.exists(path))
			return false;
		const bool ok = session_read_lines(
			path,
			[](const char** lines, size_t line_count, void* pointer) -> bool {
				ReadSetContext* context = static_cast<ReadSetContext*>(pointer);
				return context->set->capture_text(SL_ROOT, lines, line_count, modulation_scope, &context->skipped);
			},
			&context
		);
		if (context.skipped > 0)
			Serial_printf(F("Scene modulation: %u lines of %s don't match a setting\n"), static_cast<unsigned>(context.skipped), path);
		return ok;
	}
#endif

bool session_scenes_save(int project_number, bool keep_tweaks) {
	#ifdef ENABLE_SD
		if (
			SL_ROOT == nullptr
			|| !objects_ready()
		)
			return false;
		if (!have_project_modulation)
			take_project_modulation_from_live();

		const uint32_t started = micros();

		// Keeping tweaks, the project's modulation becomes what's playing, except what a scene has
		// changed: that keeps the project's value. Either way, nothing you hear changes.
		bool ok = true;
		if (keep_tweaks) {
			ok = work_changed->capture_host(SL_ROOT, modulation_scope, is_modulation_on_top)
				&& work_live->capture_host(SL_ROOT, modulation_scope, is_modulation_not_on_top)
				&& merge_project_modulation(*work_moves, *project_modulation, *work_changed, *work_live);
			if (ok) {
				SL_SnapshotSet* swap = project_modulation;
				project_modulation = work_moves;
				work_moves = swap;
			}
		}
		work_live->clear();
		work_changed->clear();
		work_moves->clear();
		restart_check(false);		// tweaks left out, or a scene's own setting tweaked, still pulse

		char path[MAX_FILEPATH];
		snprintf(path, sizeof(path), FILEPATH_MODULATION_FOLDER_FORMAT, project_number);
		if (!SD.exists(path))
			SD.mkdir(path);
		snprintf(path, sizeof(path), FILEPATH_MODULATION_PROJECT_FORMAT, project_number);
		if (!write_set(path, project_modulation))
			ok = false;
		unsigned saved = 0;
		for (uint8_t section = 0; section < NUM_SONG_SECTIONS; ++section) {
			snprintf(path, sizeof(path), FILEPATH_MODULATION_SCENE_FORMAT, project_number, section + 1);
			if (scene_modulation[section]->count == 0) {
				if (SD.exists(path))
					SD.remove(path);
				continue;
			}
			if (!write_set(path, scene_modulation[section]))
				ok = false;
			++saved;
		}
		Serial_printf(
			F("Scene modulation: saved with project %i: the project's %u settings, %u scenes, in %lu us%s\n"),
			project_number,
			static_cast<unsigned>(project_modulation->count),
			saved,
			static_cast<unsigned long>(micros() - started),
			ok ? "" : " - SOME FAILED"
		);
		return ok;
	#else
		(void)project_number;
		return true;
	#endif
}

bool session_scenes_load(int project_number) {
	#ifdef ENABLE_SD
		if (
			SL_ROOT == nullptr
			|| !objects_ready()
		)
			return false;
		const uint32_t started = micros();
		requested_store = -1;
		requested_clear = -1;
		launched_section = -1;
		char path[MAX_FILEPATH];
		snprintf(path, sizeof(path), FILEPATH_MODULATION_PROJECT_FORMAT, project_number);
		bool ok = true;
		if (read_set(path, work_moves)) {
			ok = work_moves->apply_strict();
		} else {
			Serial_printf(F("Scene modulation: project %i has none saved, so it's what's playing\n"), project_number);
		}
		work_moves->clear();
		// all of it, including settings the file doesn't have
		if (!take_project_modulation_from_live())
			ok = false;

		unsigned loaded = 0;
		for (uint8_t section = 0; section < NUM_SONG_SECTIONS; ++section) {
			snprintf(path, sizeof(path), FILEPATH_MODULATION_SCENE_FORMAT, project_number, section + 1);
			if (read_set(path, scene_modulation[section]))
				++loaded;
		}

		// the playing scene's applies now, on top of the project's
		applied = scene_current();
		scenes_on_top = scene_bit(applied);
		const SL_SnapshotSet* scene = scene_set(applied);
		if (
			scene != nullptr
			&& scene->count > 0
			&& !scene_modulation[applied]->apply_strict()
		)
			ok = false;
		restart_check(true);
		Serial_printf(
			F("Scene modulation: loaded project %i: the project's %u settings, %u scenes, in %lu us%s\n"),
			project_number,
			static_cast<unsigned>(project_modulation->count),
			loaded,
			static_cast<unsigned long>(micros() - started),
			ok ? "" : " - SOME FAILED"
		);
		return ok;
	#else
		(void)project_number;
		return true;
	#endif
}

#endif
