#pragma once

// Reading the SD card without allocating. Teensy's SD.open() and openNextFile() each `new` a
// File object; SdFat's own files (FsFile) can live on the stack instead. (SD.h #undefs its
// SDFAT_FILE macro at the end, so FsFile is named directly: it is what SDFAT_FILE means on the 4.1.)
// Use these in anything that runs after setup().

#ifdef ENABLE_SD

#include <SD.h>

// Called for each entry in a folder; return false to stop early
typedef bool (*SdFolderEntryCallback)(const char *name, bool is_directory, void *context);

// Calls on_entry for each entry in folder. False if folder can't be opened or isn't a folder.
// Names longer than SD_LISTING_NAME_SIZE-1 characters are skipped.
#define SD_LISTING_NAME_SIZE 64
inline bool sd_list_folder(const char *folder, SdFolderEntryCallback on_entry, void *context) {
	FsFile directory = SD.sdfs.open(folder, O_RDONLY);
	if (!directory) {
		return false;
	}
	if (!directory.isDirectory()) {
		directory.close();
		return false;
	}

	FsFile entry;
	char name[SD_LISTING_NAME_SIZE];
	while (entry.openNext(&directory, O_RDONLY)) {
		const bool is_directory = entry.isDirectory();
		const size_t length = entry.getName(name, sizeof(name));
		entry.close();
		if (length == 0) {
			continue;
		}
		if (!on_entry(name, is_directory, context)) {
			break;
		}
	}
	directory.close();
	return true;
}

#endif
