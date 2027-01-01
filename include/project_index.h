#pragma once

// Which project numbers have been saved, when, and their names, read from the SD card.
// A project counts as saved only if project<N>/project.txt exists: loading an
// empty number creates its folder, so a folder alone means nothing.
// The date is the file's modify time, which the SD library stamps from the RTC.
//
// Names are in their own small file, project<N>/name.txt, so that any project can be
// renamed without loading it, saving it or changing its date.
//
// Scans run in the main loop only (at boot, from the console, after a save).

#include "project_index_core.h"

class ProjectIndex : public ProjectIndexCore {
	public:
		// walks the SD root for project<N> folders; returns how many projects were found
		uint16_t rescan();

		// re-reads one project's date and name (after saving it)
		void refresh(int number);

		// names a saved project, on the SD card too; an empty name removes it
		bool save_name(int number, const char *name);

		// names a saved project with a new word pair, eg "blue-otter"
		bool save_generated_name(int number);

		// how long the last rescan() took
		uint32_t last_scan_micros = 0;

	private:
		// rescan()'s callback for each entry in the SD root (sd_listing.h)
		static bool add_project_folder(const char *folder_name, bool is_directory, void *context);
};

extern ProjectIndex project_index;
