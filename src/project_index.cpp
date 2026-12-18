#include <Arduino.h>
#include "Config.h"
#include <TimeLib.h>
#include <shared_debug.h>

#include "project_index.h"
#include "storage.h"
#include "sd_listing.h"

ProjectIndex project_index;

#ifdef ENABLE_SD
	// the date of project<N>/project.txt; false if it doesn't exist
	static bool read_project_saved_time(int number, ProjectSavedTime &saved) {
		char filename[MAX_FILEPATH];
		snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_SETTINGS_FORMAT, number);

		// SdFat's file on the stack: SD.open() would allocate (sd_listing.h)
		FsFile file = SD.sdfs.open(filename, O_RDONLY);
		if (!file) return false;

		saved = ProjectSavedTime();
		uint16_t fat_date = 0;
		uint16_t fat_time = 0;
		if (
			file.getModifyDateTime(&fat_date, &fat_time)
			&& (fat_date != 0 || fat_time != 0)
		) {
			saved.year = FS_YEAR(fat_date);
			saved.month = FS_MONTH(fat_date);
			saved.day = FS_DAY(fat_date);
			saved.hour = FS_HOUR(fat_time);
			saved.minute = FS_MINUTE(fat_time);
		}
		file.close();
		return true;
	}

	// the first line of project<N>/name.txt; empty if it doesn't exist
	static void read_project_name(int number, char *name, size_t size) {
		name[0] = '\0';

		char filename[MAX_FILEPATH];
		snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_NAME_FORMAT, number);
		FsFile file = SD.sdfs.open(filename, O_RDONLY);
		if (!file) return;

		char text[PROJECT_NAME_SIZE * 2];
		const int length = file.read(text, sizeof(text) - 1);
		file.close();
		if (length < 0) return;

		text[length] = '\0';
		clean_project_name(text, name, size);
	}
#endif

#ifdef ENABLE_SD
	// rescan(): adds each project<N> folder that has a project.txt
	bool ProjectIndex::add_project_folder(const char *folder_name, bool is_directory, void *context) {
		ProjectIndex *index = static_cast<ProjectIndex *>(context);
		const int number = parse_project_folder_name(folder_name);
		if (
			!is_directory
			|| number < 0
		) {
			return true;
		}

		ProjectSavedTime saved;
		if (
			!read_project_saved_time(number, saved)
			|| !index->set(number, saved)
		) {
			return true;
		}

		char name[PROJECT_NAME_SIZE];
		read_project_name(number, name, sizeof(name));
		index->set_name(number, name);
		return true;
	}
#endif

uint16_t ProjectIndex::rescan() {
	const uint32_t micros_start = micros();
	clear();

	#ifdef ENABLE_SD
		if (!sd_list_folder("/", add_project_folder, this)) {
			Serial_println(F("ProjectIndex::rescan(): couldn't open the SD root"));
			return 0;
		}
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
			FsFile file = SD.sdfs.open(filename, O_WRONLY | O_CREAT | O_TRUNC);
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
