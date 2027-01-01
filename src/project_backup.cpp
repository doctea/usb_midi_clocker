#include <Arduino.h>
#include "Config.h"
#include <shared_debug.h>

#include "project_backup.h"
#include "project_index.h"
#include "storage.h"
#include "sd_listing.h"
#include "session/session_scene_context.h"		// defines SESSION_SCENE_CONTEXTS if it's built

#ifdef ENABLE_SD
	// Files are copied here first, and the folder is renamed once they all have been. The project list
	// ignores this name, so an unfinished copy never looks like a project.
	#define FILEPATH_BACKUP_TEMP_FORMAT "copying%i"

	// Inside a project's folder
	static const char* const previous_folder = "previous";		// the version the last save replaced
	static const char* const keeping_folder = "keeping";		// copies made while a save is under way
	static const char* const swapping_folder = "swapping";		// the replaced version, during a restore

	static constexpr int highest_backup_number = 999;
	static constexpr uint8_t max_folder_depth = 3;

	struct FolderCopy {
		const char* from;
		const char* to;
		uint8_t depth;
		uint16_t files;
		bool ok;
	};

	static bool copy_file(const char* from, const char* to) {
		// SdFat's files on the stack: SD.open() would allocate (sd_listing.h)
		FsFile source = SD.sdfs.open(from, O_RDONLY);
		if (!source) return false;

		FsFile copy = SD.sdfs.open(to, O_WRONLY | O_CREAT | O_EXCL);
		if (!copy) {
			source.close();
			return false;
		}

		uint8_t sector[512];
		uint64_t copied = 0;
		bool ok = true;
		while (ok) {
			const int got = source.read(sector, sizeof(sector));
			if (got <= 0) break;

			ok = copy.write(sector, static_cast<size_t>(got)) == static_cast<size_t>(got);
			copied += got;
		}
		if (copied != source.fileSize())
			ok = false;		// a read failed part of the way
		source.close();
		if (!copy.close())
			ok = false;
		return ok;
	}

	static bool copy_folder(const char* from, const char* to, uint8_t depth, uint16_t& files);

	// sd_list_folder()'s callback. Stops at the first failure.
	static bool copy_entry(const char* name, bool is_directory, void* context) {
		FolderCopy* folder = static_cast<FolderCopy*>(context);
		char from[MAX_FILEPATH];
		char to[MAX_FILEPATH];
		snprintf(from, sizeof(from), "%s/%s", folder->from, name);
		snprintf(to, sizeof(to), "%s/%s", folder->to, name);

		if (
			is_directory
			&& folder->depth == 0
			&& (strcmp(name, previous_folder) == 0 || strcmp(name, keeping_folder) == 0)
		)
			return true;		// a backup is of the project as it is now

		if (is_directory) {
			folder->ok = copy_folder(from, to, folder->depth + 1, folder->files);
		} else {
			folder->ok = copy_file(from, to);
			if (folder->ok)
				++folder->files;
		}
		if (!folder->ok)
			Serial_printf(F("Backup: couldn't copy %s\n"), from);
		return folder->ok;
	}

	static bool copy_folder(const char* from, const char* to, uint8_t depth, uint16_t& files) {
		if (depth > max_folder_depth) return false;
		if (!SD.sdfs.mkdir(to)) return false;

		FolderCopy folder = {from, to, depth, files, true};
		const bool listed = sd_list_folder(from, copy_entry, &folder);
		files = folder.files;
		return listed && folder.ok;
	}

	// The lowest number with no folder at all: an empty project's folder may hold old files
	static int unused_backup_number() {
		char path[MAX_FILEPATH];
		for (int number = project_index.lowest_free(); number <= highest_backup_number; ++number) {
			snprintf(path, sizeof(path), FILEPATH_PROJECT_FOLDER_FORMAT, number);
			if (SD.sdfs.exists(path)) continue;

			snprintf(path, sizeof(path), FILEPATH_BACKUP_TEMP_FORMAT, number);
			if (!SD.sdfs.exists(path))
				return number;
		}
		return -1;
	}

	// e.g. "project18/previous/clips"; folder can be nullptr
	static void project_path(char* path, size_t size, int project_number, const char* folder, const char* name) {
		if (folder == nullptr)
			snprintf(path, size, "project%i/%s", project_number, name);
		else
			snprintf(path, size, "project%i/%s/%s", project_number, folder, name);
	}

	static bool remove_folder(const char* path);

	static bool remove_entry(const char* name, bool is_directory, void* context) {
		char path[MAX_FILEPATH];
		snprintf(path, sizeof(path), "%s/%s", static_cast<const char*>(context), name);
		if (is_directory)
			return remove_folder(path);
		return SD.sdfs.remove(path);
	}

	// True if it's gone, or wasn't there
	static bool remove_folder(const char* path) {
		if (!SD.sdfs.exists(path)) return true;

		sd_list_folder(path, remove_entry, const_cast<char*>(path));
		return SD.sdfs.rmdir(path);		// fails if anything is left in it
	}

	// Moves a file or folder between two folders of a project. True if there was nothing to move.
	static bool move_part(int project_number, const char* from_folder, const char* to_folder, const char* name) {
		char from[MAX_FILEPATH];
		char to[MAX_FILEPATH];
		project_path(from, sizeof(from), project_number, from_folder, name);
		project_path(to, sizeof(to), project_number, to_folder, name);
		if (!SD.sdfs.exists(from)) return true;

		if (SD.sdfs.rename(from, to)) return true;

		Serial_printf(F("Couldn't move %s to %s\n"), from, to);
		return false;
	}

	static uint32_t keeping_took = 0;		// microseconds, added to a save

	bool copy_sd_file(const char* from, const char* to) {
		return copy_file(from, to);
	}

	void previous_version_path(char* path, size_t size, int project_number, const char* name) {
		project_path(path, size, project_number, previous_folder, name);
	}
#endif

// The project's own files stay where they are until the new project.txt is safely written, so a save
// that fails leaves both versions as they were.
bool begin_keeping_previous(int project_number) {
	#ifdef ENABLE_SD
		const uint32_t started = micros();
		char from[MAX_FILEPATH];
		char to[MAX_FILEPATH];
		project_path(from, sizeof(from), project_number, nullptr, "project.txt");
		if (!SD.sdfs.exists(from)) return false;		// not saved before: nothing to keep

		char folder[MAX_FILEPATH];
		project_path(folder, sizeof(folder), project_number, nullptr, keeping_folder);
		project_path(to, sizeof(to), project_number, keeping_folder, "project.txt");
		bool ok = remove_folder(folder)
			&& SD.sdfs.mkdir(folder)
			&& copy_file(from, to);

		project_path(from, sizeof(from), project_number, nullptr, "name.txt");
		project_path(to, sizeof(to), project_number, keeping_folder, "name.txt");
		if (
			ok
			&& SD.sdfs.exists(from)
		)
			ok = copy_file(from, to);

		if (!ok)
			Serial_printf(F("Couldn't keep the previous version of project %i: saving anyway\n"), project_number);
		keeping_took = micros() - started;
		return ok;
	#else
		(void)project_number;
		return false;
	#endif
}

// The clips and modulation are written afresh by every save, so their folders are moved, not copied.
void finish_keeping_previous(int project_number) {
	#ifdef ENABLE_SD
		const uint32_t started = micros();
		char keeping[MAX_FILEPATH];
		char previous[MAX_FILEPATH];
		project_path(keeping, sizeof(keeping), project_number, nullptr, keeping_folder);
		project_path(previous, sizeof(previous), project_number, nullptr, previous_folder);
		bool ok = remove_folder(previous)
			&& SD.sdfs.rename(keeping, previous);
		#ifdef ENABLE_SESSION
			if (ok)
				ok = move_part(project_number, nullptr, previous_folder, "clips");
		#endif
		#ifdef SESSION_SCENE_CONTEXTS
			if (ok)
				ok = move_part(project_number, nullptr, previous_folder, "modulation");
		#endif
		keeping_took += micros() - started;
		Serial_printf(
			F("Previous version of project %i %s (%lu us)\n"),
			project_number,
			ok ? "kept" : "NOT fully kept",
			static_cast<unsigned long>(keeping_took)
		);
	#else
		(void)project_number;
	#endif
}

bool restore_previous_project(int project_number) {
	#ifdef ENABLE_SD
		char path[MAX_FILEPATH];
		project_path(path, sizeof(path), project_number, previous_folder, "project.txt");
		if (!SD.sdfs.exists(path)) {
			Serial_printf(F("Project %i has no previous version\n"), project_number);
			return false;
		}
		char swapping[MAX_FILEPATH];
		project_path(swapping, sizeof(swapping), project_number, nullptr, swapping_folder);
		if (SD.sdfs.exists(swapping)) {
			// it may hold the only copy of something, so it's left for you to look at
			Serial_printf(F("An earlier restore didn't finish: check %s on a computer first\n"), swapping);
			return false;
		}
		if (!SD.sdfs.mkdir(swapping)) return false;

		static const char* const parts[] = {"project.txt", "name.txt", "clips", "modulation"};
		bool ok = true;
		for (const char* part : parts) {
			ok = ok
				&& move_part(project_number, nullptr, swapping_folder, part)
				&& move_part(project_number, previous_folder, nullptr, part);
		}

		char previous[MAX_FILEPATH];
		project_path(previous, sizeof(previous), project_number, nullptr, previous_folder);
		ok = ok
			&& SD.sdfs.rmdir(previous)
			&& SD.sdfs.rename(swapping, previous);
		project_index.refresh(project_number);
		if (!ok)
			Serial_printf(F("Restore didn't finish: the replaced files are in %s\n"), swapping);
		return ok;
	#else
		(void)project_number;
		return false;
	#endif
}

#ifdef ENABLE_SD
	// Without its line ending. False at the end of the file.
	static bool read_line(FsFile& file, char* line, size_t size) {
		if (file.fgets(line, static_cast<int>(size)) <= 0) return false;

		line[strcspn(line, "\r\n")] = '\0';
		return true;
	}

	static void print_file_differences(int project_number, const char* name) {
		static constexpr unsigned most_shown = 40;
		char now_path[MAX_FILEPATH];
		char previous_path[MAX_FILEPATH];
		project_path(now_path, sizeof(now_path), project_number, nullptr, name);
		project_path(previous_path, sizeof(previous_path), project_number, previous_folder, name);
		FsFile now_file = SD.sdfs.open(now_path, O_RDONLY);
		FsFile previous_file = SD.sdfs.open(previous_path, O_RDONLY);
		if (
			!now_file
			|| !previous_file
		) {
			const char* where = "neither version";
			if (now_file)
				where = "this version only";
			else if (previous_file)
				where = "the previous version only";
			Serial_printf(F("  %s: in %s\n"), name, where);
			now_file.close();
			previous_file.close();
			return;
		}

		char now_line[512];
		char previous_line[512];
		unsigned different = 0;
		while (true) {
			const bool have_now = read_line(now_file, now_line, sizeof(now_line));
			const bool have_previous = read_line(previous_file, previous_line, sizeof(previous_line));
			if (
				!have_now
				&& !have_previous
			)
				break;
			if (!have_now)
				now_line[0] = '\0';
			if (!have_previous)
				previous_line[0] = '\0';
			if (strcmp(now_line, previous_line) == 0) continue;

			++different;
			if (different <= most_shown)
				Serial_printf(F("    was %s\n    now %s\n"), previous_line, now_line);
		}
		now_file.close();
		previous_file.close();
		if (different == 0)
			Serial_printf(F("  %s: the same\n"), name);
		else
			Serial_printf(F("  %s: %u lines differ%s\n"), name, different, different > most_shown ? " (the first 40 shown)" : "");
	}
#endif

void print_project_differences(int project_number) {
	#ifdef ENABLE_SD
		Serial_printf(F("Project %i, as last saved, against its previous version:\n"), project_number);
		print_file_differences(project_number, "project.txt");
		print_file_differences(project_number, "modulation/project.txt");
	#else
		(void)project_number;
	#endif
}

int backup_project(int project_number) {
	#ifdef ENABLE_SD
		char path[MAX_FILEPATH];
		snprintf(path, sizeof(path), FILEPATH_PROJECT_SETTINGS_FORMAT, project_number);
		if (!SD.sdfs.exists(path)) {
			Serial_printf(F("Backup: project %i hasn't been saved\n"), project_number);
			return -1;
		}
		const int backup_number = unused_backup_number();
		if (backup_number < 0) {
			Serial_println(F("Backup: no unused project number"));
			return -1;
		}

		const uint32_t started = millis();
		snprintf(path, sizeof(path), FILEPATH_PROJECT_FOLDER_FORMAT, project_number);
		char temp_path[MAX_FILEPATH];
		snprintf(temp_path, sizeof(temp_path), FILEPATH_BACKUP_TEMP_FORMAT, backup_number);
		uint16_t files = 0;
		if (!copy_folder(path, temp_path, 0, files)) {
			Serial_printf(F("Backup FAILED (is the card full?). The unfinished copy is in %s: safe to delete\n"), temp_path);
			return -1;
		}
		snprintf(path, sizeof(path), FILEPATH_PROJECT_FOLDER_FORMAT, backup_number);
		if (!SD.sdfs.rename(temp_path, path)) {
			Serial_printf(F("Backup FAILED: couldn't rename %s to %s\n"), temp_path, path);
			return -1;
		}

		project_index.refresh(backup_number);
		char original_name[PROJECT_NAME_SIZE];
		snprintf(original_name, sizeof(original_name), "%s", project_index.name_of(project_number));
		if (original_name[0] == '\0')
			snprintf(original_name, sizeof(original_name), "project %i", project_number);
		char name[PROJECT_NAME_SIZE];
		snprintf(name, sizeof(name), "%.19s bak", original_name);
		project_index.save_name(backup_number, name);

		Serial_printf(
			F("Backup: copied %u files in %lu ms\n"),
			static_cast<unsigned>(files),
			static_cast<unsigned long>(millis() - started)
		);
		return backup_number;
	#else
		(void)project_number;
		return -1;
	#endif
}
