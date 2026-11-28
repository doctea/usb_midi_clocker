#include <Arduino.h>
#include "session_controller.h"
#include "settings_root.h"	// defines SettingsRoot; also pulls in storage.h, project.h, behaviour_manager.h
#include "storage.h"				// idempotent re-include (pragma once)
#include "project.h"				// idempotent
#include "behaviours/behaviour_manager.h"	// idempotent

#include "mymenu/menu_fileviewers.h"

#include <cstddef>
#include <util/atomic.h>

#include <vlpp_arena.h>

// // Buffer in EXTMEM (one slow PSRAM malloc); metadata in fast DTCM
// EXTMEM static char vlpp_pool[65536];					 // tune this size
// static VLPP_ArenaBase vlpp_arena_obj(vlpp_pool, sizeof(vlpp_pool));

#ifndef READ_FILE_BUF_SIZE
	#define READ_FILE_BUF_SIZE (131072) // should give us a buffer size of 128k for files
#endif

#ifndef SCENE_CHANGESET_ARENA_SIZE
	#define SCENE_CHANGESET_ARENA_SIZE (512 * 1024)
#endif

#ifdef ENABLE_SD
	#include "SD.h"
#endif
#ifdef ENABLE_USB
	#include <USBHost_t36.h>
#endif

//#include "SdFat.h"
#include <SPI.h>
namespace storage {

savestate current_state; 

static volatile bool scene_load_pending = false;
static volatile int pending_scene_project = 0;
static volatile uint8_t pending_scene_number = 0;

#ifdef ENABLE_SD
	alignas(std::max_align_t) EXTMEM static char scene_stage_pool[SCENE_CHANGESET_ARENA_SIZE];
	alignas(std::max_align_t) EXTMEM static char scene_undo_pool[SCENE_CHANGESET_ARENA_SIZE];
	static SL_ArenaBase scene_stage_arena(scene_stage_pool, sizeof(scene_stage_pool));
	static SL_ArenaBase scene_undo_arena(scene_undo_pool, sizeof(scene_undo_pool));

	static void* scene_stage_alloc(size_t size) {
		return scene_stage_arena.allocate(size, alignof(std::max_align_t));
	}

	static void* scene_undo_alloc(size_t size) {
		return scene_undo_arena.allocate(size, alignof(std::max_align_t));
	}

	static void scene_arena_free(void*) {}

	static SL_ChangeSet staged_scene(SL_SCOPE_SCENE, scene_stage_alloc, scene_arena_free);
	static SL_ChangeSet scene_undo(SL_SCOPE_SCENE, scene_undo_alloc, scene_arena_free);
#endif

/**
 * hex2int - from https://stackoverflow.com/questions/10156409/convert-hex-string-char-to-int
 * take a hex string and convert it to a 32bit number (max 8 hex digits)
 */
uint32_t hex2int(char *hex) {
	uint32_t val = 0;
	while (*hex) {
		// get current character then increment
		uint8_t byte = *hex++; 
		// transform hex character to the 4bit equivalent number, using the ascii table indexes
		if (byte >= '0' && byte <= '9') byte = byte - '0';
		else if (byte >= 'a' && byte <='f') byte = byte - 'a' + 10;
		else if (byte >= 'A' && byte <='F') byte = byte - 'A' + 10;		
		// shift 4 to make space for new digit, and add the 4 bits of the new digit 
		val = (val << 4) | (byte & 0xF);
	}
	return val;
}

#ifdef ENABLE_USB
	bool log_usb_diagnostics_after_reset(bool watchdog_reset) {
		#if USBHOST_T36_ENABLE_DIAGNOSTICS
			const auto progress = USBHost::getPreviousDiagnosticProgress();
			const auto error = USBHost::getDiagnosticInfo();
			if (!watchdog_reset && progress.phase == USBHost::DiagnosticPhase::None &&
				!(error.previous_boot && error.count > 0)) return false;
			#ifdef ENABLE_SD
				if (!SD.mediaPresent()) {
					Serial_println("USB reset snapshot: SD unavailable");
					return false;
				}
				File file = SD.open("usb_debug.log", FILE_WRITE);
				if (!file) {
					Serial_println("USB reset snapshot: cannot open usb_debug.log");
					return false;
				}
				file.println("----- USB reset snapshot -----");
				file.printf("Watchdog reset: %s\n", watchdog_reset ? "yes" : "no/unknown");
				file.printf("Previous phase: %s at %lu ms\n", USBHost::diagnosticPhaseName(progress.phase),
							(unsigned long)progress.at_ms);
				file.println("Phase is last foreground operation, not proof of fault location.");
				if (error.previous_boot && error.count > 0) {
					file.printf("Prior USB error records=%lu last=%s at=%lu ms state=%u detail=%08lX\n",
								(unsigned long)error.count, USBHost::diagnosticErrorName(error.error),
								(unsigned long)error.at_ms, error.state, (unsigned long)error.detail);
					file.printf("Device=%04X:%04X address=%u hub=%u port=%u\n",
								error.vid, error.pid, error.address, error.hub, error.port);
				} else {
					file.println("No retained USB error event.");
				}
				file.println("-----");
				const bool saved = !file.getWriteError();
				file.close();
				return saved;
			#else
				return false;
			#endif
		#else
			(void)watchdog_reset;
			return false;
		#endif
	}

	void dump_usb_diagnostic_log() {
		#ifdef ENABLE_SD
			File file = SD.open("usb_debug.log", FILE_READ);
			if (file) {
				while (file.available()) 
					Serial.write(file.read());
				file.close();
				return;
			}
		#endif
		Serial_println("USB diagnostic log unavailable");
	}

	void clear_usb_diagnostic_log() {
		#ifdef ENABLE_SD
			if (SD.mediaPresent() && SD.remove("usb_debug.log")) {
			Serial_println("Deleted usb_debug.log");
			return;
			}
		#endif
		Serial_println("USB diagnostic log not deleted");
	}
#endif

void log_crashreport() {
	#ifdef ENABLE_SD
		if (SD.mediaPresent()) {
			File f = SD.open("crashreport.log", O_WRONLY | O_CREAT);
			if (f) {
				f.println("-----");
				f.print(CrashReport);
				f.println("-----");
				f.close();
			}
		}
	#endif
}

void dump_crashreport_log() {
	#ifdef ENABLE_SD
		File f = SD.open("crashreport.log", FILE_READ);
		f.setTimeout(0);
		if (f) {
			while (String line = f.readStringUntil('\n')) {
				// f.println(line);
				Serial.print(line);
				Serial.print("\r\n");
			}
		} else {
			Serial_println("dump_crashreport_log: crashreport.log not found");
			messages_log_add("crashreport.log not found");
		}
	#else
		Serial_println("dump_crashreport_log: SD not enabled");
		messages_log_add("SD not enabled");
	#endif
}

void clear_crashreport_log() {
	#ifdef ENABLE_SD
		if (!SD.mediaPresent()) {
			messages_log_add("No media present");
			return;
		} else {
			if (SD.remove("crashreport.log")) {
				messages_log_add("Deleted crashreport.log");
			} else {
				messages_log_add("Failed to remove crashreport.log");
			}
		}
	#else
		Serial_println("clear_crashreport_log: SD not enabled");
		messages_log_add("SD not enabled");
	#endif
}

// force a crash, for testing CrashReport purposes
void force_crash() {
	messages_log_add("Forcing crash!");
	Serial_println("Forcing crash!"); Serial_flush();
	*(volatile uint32_t *)0x30000000 = 0;
}

#ifdef ENABLE_SD
const int chipSelect = BUILTIN_SDCARD;
#endif

FLASHMEM
void make_project_folders(int project_number) {
#ifdef ENABLE_SD
ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
	char path[MAX_FILEPATH];
	snprintf(path, MAX_FILEPATH, "project%i", project_number);
	//Serial.printf(F("Checking exists %s.."), path);
	if (!SD.exists(path)) {
		//Serial.println(F("making!\n"));
		SD.mkdir(path);
	} else {
		//Serial.println(F("exists!\n"));
	}
	
	snprintf(path, MAX_FILEPATH, "project%i/sequences", project_number);
	//Serial.printf("Checking exists %s..", path);
	if (!SD.exists(path)) {
		//Serial.println(F("making!\n"));
		SD.mkdir(path);
	} else {
		//Serial.println(F("exists!\n"));
	}

	snprintf(path, MAX_FILEPATH, "project%i/loops", project_number);
	//Serial.printf("Checking exists %s..", path);
	if (!SD.exists(path)) {
		//Serial.println(F("making!\n"));
		SD.mkdir(path);
	} else {
		//Serial.println(F("exists!\n"));
	}

	snprintf(path, MAX_FILEPATH, "project%i/sections", project_number);
	//Serial.printf("Checking exists %s..", path);
	if (!SD.exists(path)) {
		//Serial.println(F("making!\n"));
		SD.mkdir(path);
	} else {
		//Serial.println(F("exists!\n"));
	}
}
#endif
}

// ---------------------------------------------------------------------------
// savestate::setup_saveable_settings()
// Registers all scene fields under path segment "scene" with SL_SCOPE_SCENE
// mask.	Called once by setup_sd() on current_state.
// ---------------------------------------------------------------------------
void savestate::setup_saveable_settings() {
set_path_segment("scene");

//vlpp_set_arena(&vlpp_arena_obj);	 // call BEFORE sl_setup_all() / menus / etc.

// Scene metadata
register_setting(new VarSetting<uint8_t>("scene_id",		"Scene", &id),						SL_SCOPE_SCENE, false);
register_setting(new VarSetting<uint8_t>("size_clocks", "Scene", &size_clocks),	 SL_SCOPE_SCENE, false);
register_setting(new VarSetting<uint8_t>("size_seqs",	 "Scene", &size_sequences), SL_SCOPE_SCENE, false);
register_setting(new VarSetting<uint8_t>("size_steps",	"Scene", &size_steps),		SL_SCOPE_SCENE, false);

// Clock multipliers — packed as 2-hex-chars-per-byte: "clock_mult=07060504..."
register_setting(new PackedByteArraySetting("clock_mult",	"Clock", clock_multiplier, NUM_CLOCKS), SL_SCOPE_SCENE, false);
// Clock delays — same format
register_setting(new PackedByteArraySetting("clock_delay", "Clock", clock_delay,			NUM_CLOCKS), SL_SCOPE_SCENE, false);

// Sequence rows — one nibble-hex setting per row, length from live size_steps pointer
char lbl[20];
for (uint8_t i = 0; i < NUM_SEQUENCES; i++) {
	snprintf(lbl, sizeof(lbl), "seq_%u", i);
	register_setting(new SequenceRowSetting(lbl, "Sequence", sequence_data[i], &size_steps), SL_SCOPE_SCENE, false);
}

// // After setup, check usage:
// Serial.printf("vlpp arena: %u / %u bytes\n",
//							 vlpp_arena_obj.bytes_used(), vlpp_arena_obj.capacity);

}

FLASHMEM void setup_sd() {
	static bool storage_initialised = false;
	if (storage_initialised) 
		return;
	#ifdef ENABLE_SD
		SD.begin(chipSelect);
		//SD.setMediaDetectPin(0xFF); // disable media detect
		Serial_printf("setup_sd() SD card initialised, media present: %i\n", SD.mediaPresent());
		storage_initialised = true;
	#else
		Serial_println("setup_sd() SD not enabled");
	#endif
	// Register savestate settings so current_state can save/load via saveloadlib
	current_state.setup_saveable_settings();
}

bool save_scene(int project_number, uint8_t scene_number, savestate *input, bool debug) {
	#ifdef ENABLE_SD
		make_project_folders(project_number);

		char filename[MAX_FILEPATH] = "";
		snprintf(filename, MAX_FILEPATH, FILEPATH_SCENE_FORMAT, project_number, scene_number);
		if (debug) Serial_printf(F("save_scene(%i, %i) writing to %s\n"), project_number, scene_number, filename);
		if (SD.exists(filename)) SD.remove(filename);

		uint32_t micros_start = micros();
		if (!sl_save_to_file(project->save_tree, filename, SL_SCOPE_SCENE)) {
			if (debug) Serial_printf(F("save_scene: sl_save_to_file failed for %s\n"), filename);
			return false;
		}
		Serial_printf("save_scene took %lu micros\n", micros() - micros_start);

		update_scene_filename(String(filename));
		messages_log_add(String("Saved snapshot ") + String(project_number) + ":" + String(scene_number));
		return true;
	#endif
	return false;
}

//void update_scene_filename(String filename);

char *get_scene_filename(int project_number, int scene_number) {
	static char filename[MAX_FILEPATH];
	snprintf(filename, MAX_FILEPATH, FILEPATH_SCENE_FORMAT, project_number, scene_number);
	return filename;
}
char *get_project_settings_filename(int project_number) {
	static char filename[MAX_FILEPATH];
	snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_SETTINGS_FORMAT, project_number);
	return filename;
}
char *get_system_settings_filename() {
	static char filename[MAX_FILEPATH];
	snprintf(filename, MAX_FILEPATH, FILEPATH_SYSTEM_SETTINGS);
	return filename;
}

bool save_system_settings(bool debug) {
	#ifdef ENABLE_SD
		if (settings_root == nullptr) {
			Serial_println(F("save_system_settings: settings_root is null"));
			return false;
		}

		char *filename = get_system_settings_filename();
		if (debug) Serial_printf(F("save_system_settings() writing to %s\n"), filename);
		if (SD.exists(filename)) {
			SD.remove(filename);
		}

		uint32_t micros_start = micros();
		bool ok = sl_save_to_file(settings_root, filename, SL_SCOPE_SYSTEM);
		if (ok) {
			Serial_printf(F("Saved system settings in %lu microseconds.\n"), micros() - micros_start);
			messages_log_add(String("Saved system settings"));
		} else {
			Serial_printf(F("Failed to save system settings to %s\n"), filename);
			messages_log_add(String("Failed to save system settings"));
		}
		update_system_settings_filename(String(filename));
		return ok;
	#endif

	return false;
}

bool load_system_settings(bool debug) {
	#ifdef ENABLE_SD
		if (settings_root == nullptr) {
			Serial_println(F("load_system_settings: settings_root is null"));
			return false;
		}

		char *filename = get_system_settings_filename();
		if (debug) Serial_printf(F("load_system_settings() opening %s\n"), filename);

		if (!SD.exists(filename)) {
			messages_log_add(String("System settings file does not exist: ") + String(filename));
			update_system_settings_filename(String(filename));
			return false;
		}

		uint32_t micros_start = micros();
		bool ok = sl_load_from_file(filename, SL_SCOPE_SYSTEM);
		if (ok) {
			Serial_printf(F("Loaded system settings in %lu microseconds.\n"), micros() - micros_start);
			messages_log_add(String("Loaded system settings"));
		} else {
			Serial_printf(F("Failed to load system settings from %s (missing or unreadable).\n"), filename);
			messages_log_add(String("No system settings file found"));
		}
		update_system_settings_filename(String(filename));
		return ok;
	#endif

	return false;
}

void queue_scene_load(int project_number, uint8_t scene_number) {
	if (scene_number >= NUM_SCENE_SLOTS_PER_PROJECT) return;
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
		pending_scene_project = project_number;
		pending_scene_number = scene_number;
		scene_load_pending = true;
	}
}

bool take_queued_scene_load(int& project_number, uint8_t& scene_number) {
	bool pending = false;
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
		if (scene_load_pending) {
			project_number = pending_scene_project;
			scene_number = pending_scene_number;
			scene_load_pending = false;
			pending = true;
		}
	}
	return pending;
}

bool load_scene(int project_number, uint8_t scene_number, savestate *output, bool debug) {
	#ifdef ENABLE_SD
		bool lock_acquired = false;
		ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
			if (!global_load_lock) {
				global_load_lock = true;
				lock_acquired = true;
			}
		}
		if (!lock_acquired) return false;

		messages_log_add(String("Loading snapshot ") + String(scene_number));
		char *filename = get_scene_filename(project_number, scene_number);
		update_scene_filename(String(filename));
		if (debug) Serial_printf(F("load_scene(%i,%i) from %s\n"), project_number, scene_number, filename);

		uint32_t micros_start = micros();
		staged_scene.clear();
		scene_stage_arena.reset();
		bool stage_ok = staged_scene.stage_file(filename);
		bool ok = stage_ok;
		uint32_t stage_us = micros() - micros_start;
		uint32_t preview_us = 0;
		uint32_t invalidate_us = 0;
		uint32_t apply_us = 0;
		bool preview_ran = false;
		bool apply_ran = false;
		bool undo_complete = true;
		SL_ChangePreview preview = {0, 0, 0};
		if (stage_ok || staged_scene.size() != 0) {
			uint32_t phase_start = micros();
			preview = staged_scene.preview(SL_ROOT);
			preview_us = micros() - phase_start;
			preview_ran = true;
			if (preview.unresolved != 0) {
				Serial_printf(F("Snapshot %i:%i has %u unresolved settings; applying the rest.\n"),
					project_number, scene_number, (unsigned)preview.unresolved);
			}
			#ifdef ENABLE_SESSION
				phase_start = micros();
				session_controller.invalidate_baseline();
				invalidate_us = micros() - phase_start;
			#endif
			phase_start = micros();
			scene_undo.clear();
			scene_undo_arena.reset();
			bool apply_ok = staged_scene.apply_best_effort(SL_ROOT, scene_undo, undo_complete);
			ok = stage_ok && apply_ok;
			if (!undo_complete) {
				scene_undo.clear();
				scene_undo_arena.reset();
			}
			apply_us = micros() - phase_start;
			apply_ran = true;
		}
		uint32_t total_us = micros() - micros_start;
		Serial_printf(F("Scene stage: %lu us, %u entries, %u/%u arena bytes.\n"),
			stage_us, (unsigned)staged_scene.size(), (unsigned)scene_stage_arena.bytes_used(),
			(unsigned)scene_stage_arena.bytes_capacity());
		if (preview_ran) {
			Serial_printf(F("Scene preview: %lu us, %u changed, %u unchanged, %u unresolved.\n"),
				preview_us, (unsigned)preview.changed, (unsigned)preview.unchanged,
				(unsigned)preview.unresolved);
		}
		if (apply_ran) {
			Serial_printf(
				F("Scene invalidate: %lu us; apply: %lu us, %u undo entries, %u/%u arena bytes.\n"),
				invalidate_us,
				apply_us,
				(unsigned)scene_undo.size(),
				(unsigned)scene_undo_arena.bytes_used(),
				(unsigned)scene_undo_arena.bytes_capacity()
			);
			if (!stage_ok) Serial_println(F("Scene staging incomplete; applied available entries."));
			if (!undo_complete) Serial_println(F("Scene undo unavailable: insufficient arena space."));
			if (!ok) Serial_println(F("Scene load partially applied; some settings failed."));
		}
		Serial_printf(F("Changeset load for snapshot %i:%i took %lu micros (result: %s).\n"),
			project_number, scene_number, total_us, ok ? "success" : "failure");

		ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
			global_load_lock = false;
		}
		#ifdef ENABLE_SESSION
			if (apply_ran && !ok) session_accept_loaded_state();
		#endif
		return ok;
	#endif
	return false;
}

bool undo_last_scene_load() {
	#ifdef ENABLE_SD
		bool lock_acquired = false;
		ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
			if (!global_load_lock) {
				global_load_lock = true;
				lock_acquired = true;
			}
		}
		if (!lock_acquired) return false;

		#ifdef ENABLE_SESSION
			if (scene_undo.size() != 0) session_controller.invalidate_baseline();
		#endif
		bool undo_attempted = scene_undo.size() != 0;
		bool ok = undo_attempted && scene_undo.apply_without_undo(SL_ROOT);
		if (ok) {
			scene_undo.clear();
			scene_undo_arena.reset();
		}
		ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
			global_load_lock = false;
		}
		#ifdef ENABLE_SESSION
			if (undo_attempted) session_accept_loaded_state();
		#endif
		return ok;
	#endif
	return false;
}

/*bool copy_directory(char *sourceDirectory, char *destinationDirectory) {
	SdFile dir;
	if (!dir.open(sourceDirectory)){
		Serial.printf("copy_directory: error opening source %s\n", sourceDirectory);
	}
	while (dir.openNext(&dir, O_RDONLY)) {
		copy_file(dir.getName(), destinationDirectory);
	}
}*/

bool copy_file(const char *sourceFile, const char *destnFile) {
	//bool irqs_enabled = __irq_enabled();
	//__disable_irq();
	SdFile myOrigFile;
	SdFile myDestFile;

	if (!myOrigFile.open(sourceFile, FILE_READ)) {
		//SD.errorHalt("opening source file for read failed");
		Serial_printf(F("Error opening source file for copy '%s'\n"), sourceFile);
		//if (irqs_enabled) __enable_irq();
		return false;
	}

	if (!myDestFile.open(destnFile, FILE_WRITE)) {
		//SD.errorHalt("opening destn file for write failed");
		Serial_printf(F("Error opening dest file for copy '%s'\n"), destnFile);
		//if (irqs_enabled) __enable_irq();
		return false;
	}		

	size_t n;	
	uint8_t buf[64];
	while ((n = myOrigFile.read(buf, sizeof(buf))) > 0) {
		myDestFile.write(buf, n);
	}

	myOrigFile.close();
	myDestFile.close();		

	//if (irqs_enabled) __enable_irq();
	return true;
}

}



void setup_saveloadlib() {
	// Register settings with saveloadlib by calling setup_saveable_settings() on an instance of each ISaveableSettingHost subclass.

	// set up pool for allocation of settings -- improves speed significantly compared to slow EXTMEM new()
	// Use the recommended SL_ArenaBase pattern: pool in EXTMEM, metadata (buf/capacity/used) in DTCM.
	// Avoid `EXTMEM static SL_Arena<N>` because static-local + EXTMEM has unreliable constructor
	// initialisation on Teensy 4.x (same class of bug as the OutputSelectorSnapshotCache EXTMEM issue).
	EXTMEM static char sl_arena_pool[SL_LIB_ARENA_POOL_SIZE];
	static SL_ArenaBase sl_arena(sl_arena_pool, sizeof(sl_arena_pool));
	sl_set_setting_arena(&sl_arena);

	// set up file read buffer for sl_load_from_file -- also much faster than EXTMEM new() on demand
	EXTMEM static char sl_file_buf[READ_FILE_BUF_SIZE];
	sl_set_file_read_buffer(sl_file_buf, READ_FILE_BUF_SIZE);

	settings_root = new SettingsRoot();

	sl_register_root(settings_root);

	uint32_t start_time = millis();
	sl_setup_all(settings_root);
	Serial_printf("setup_saveloadlib: Finished sl_setup_all in %i millis.\n", millis()-start_time);

	//sl_validate_tree(settings_root, Serial);

	// Wire the save tree into Project so Project::save_project_settings() can
	// call sl_save_to_file without needing to know the full SettingsRoot type.
	project->save_tree = settings_root;
	#ifdef ENABLE_SESSION
		setup_session_targets(settings_root);
	#endif
}

SettingsRoot *settings_root;
