#include <Arduino.h>
#include "Config.h"
#include <TimeLib.h>
#include <shared_debug.h>

#include "project_index.h"
#include "storage.h"

ProjectIndex project_index;

#ifdef ENABLE_SD
	// the date of project<N>/project.txt; false if it doesn't exist
	static bool read_project_saved_time(int number, ProjectSavedTime &saved) {
		char filename[MAX_FILEPATH];
		snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_SETTINGS_FORMAT, number);

		File file = SD.open(filename, FILE_READ);
		if (!file) return false;

		saved = ProjectSavedTime();
		DateTimeFields fields;
		if (file.getModifyTime(fields)) {
			saved.year = fields.year + 1900;
			saved.month = fields.mon + 1;
			saved.day = fields.mday;
			saved.hour = fields.hour;
			saved.minute = fields.min;
		}
		file.close();
		return true;
	}

	// the first line of project<N>/name.txt; empty if it doesn't exist
	static void read_project_name(int number, char *name, size_t size) {
		name[0] = '\0';

		char filename[MAX_FILEPATH];
		snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_NAME_FORMAT, number);
		File file = SD.open(filename, FILE_READ);
		if (!file) return;

		char text[PROJECT_NAME_SIZE * 2];
		const size_t length = file.read(text, sizeof(text) - 1);
		file.close();
		if (length >= sizeof(text)) return;     // a failed read returns -1

		text[length] = '\0';
		clean_project_name(text, name, size);
	}
#endif

uint16_t ProjectIndex::rescan() {
	const uint32_t micros_start = micros();
	clear();

	#ifdef ENABLE_SD
		File root = SD.open("/");
		if (!root) {
			Serial_println(F("ProjectIndex::rescan(): couldn't open the SD root"));
			return 0;
		}

		while (true) {
			File entry = root.openNextFile();
			if (!entry) break;

			const bool is_directory = entry.isDirectory();
			const int number = parse_project_folder_name(entry.name());
			entry.close();
			if (!is_directory || number < 0) continue;

			ProjectSavedTime saved;
			if (!read_project_saved_time(number, saved) || !set(number, saved)) continue;

			char name[PROJECT_NAME_SIZE];
			read_project_name(number, name, sizeof(name));
			set_name(number, name);
		}
		root.close();
	#endif

	last_scan_micros = micros() - micros_start;
	return count();
}

void ProjectIndex::refresh(int number) {
	#ifdef ENABLE_SD
		ProjectSavedTime saved;
		if (!read_project_saved_time(number, saved)) {
			remove(number);
			return;
		}
		set(number, saved);

		char name[PROJECT_NAME_SIZE];
		read_project_name(number, name, sizeof(name));
		set_name(number, name);
	#endif
}

bool ProjectIndex::save_name(int number, const char *name) {
	if (!contains(number)) return false;

	char cleaned[PROJECT_NAME_SIZE];
	clean_project_name(name, cleaned, sizeof(cleaned));

	#ifdef ENABLE_SD
		char filename[MAX_FILEPATH];
		snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_NAME_FORMAT, number);
		// FILE_WRITE would append to the old name
		if (SD.exists(filename) && !SD.remove(filename)) return false;

		if (cleaned[0] != '\0') {
			File file = SD.open(filename, FILE_WRITE);
			if (!file) {
				refresh(number);    // the old name has gone
				return false;
			}
			const size_t length = strlen(cleaned);
			const bool written = file.write((const uint8_t *)cleaned, length) == length;
			file.close();
			if (!written) {
				refresh(number);
				return false;
			}
		}
	#endif

	return set_name(number, cleaned);
}

bool ProjectIndex::save_generated_name(int number) {
	char name[PROJECT_NAME_SIZE];
	generate_unused_name((uint32_t)now() ^ micros(), name, sizeof(name));
	return save_name(number, name);
}
