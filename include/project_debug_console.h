#pragma once

// Serial console commands for project management (called from debug_console.h).

#include <shared_debug.h>
#include "project.h"
#include "project_index.h"

inline void print_project_console_help() {
	Serial_println("    projects - Rescan the SD card and list saved projects with their names and last-saved dates");
	Serial_println("    name [text] - Show the loaded project's name, or change it (up to 23 characters)");
	Serial_println("    save new - Save everything to the lowest unused project number, and switch to it");
}

// save new: as "save all", but to the lowest unused project number
inline void execute_save_new_console_command() {
	const int saved_to = project->save_everything_to_new();
	if (saved_to < 0) {
		Serial_println("Save everything to new project FAILED");
		return;
	}
	Serial_printf("Saved everything to new project %i, now loaded\n", saved_to);
}

// name: show the loaded project's name; name <text>: change it. The text arrives split
// into its first word and the rest.
inline void execute_name_console_command(const char *first_word, const char *rest) {
	const int number = project->getProjectNumber();
	if (!project_index.contains(number)) {
		Serial_printf("Project %i hasn't been saved yet: save it before naming it\n", number);
		return;
	}

	if (first_word[0] != '\0') {
		char name[128];
		snprintf(name, sizeof(name), "%s %s", first_word, rest);
		if (!project_index.save_name(number, name)) {
			Serial_printf("Couldn't save the name of project %i\n", number);
			return;
		}
	}
	Serial_printf("Project %i name: '%s'\n", number, project_index.name_of(number));
}

// projects: rescan, then list every saved project
inline void execute_projects_console_command() {
	project_index.rescan();

	Serial_printf(
		"Saved projects: %u (scan took %lu us)\n",
		project_index.count(),
		(unsigned long)project_index.last_scan_micros
	);

	char saved_text[32];
	for (uint16_t i = 0 ; i < project_index.count() ; i++) {
		const ProjectIndexEntry &entry = project_index.at(i);
		format_project_saved(entry.saved, saved_text, sizeof(saved_text));
		const char marker = (entry.number == project->getProjectNumber()) ? '*' : ' ';
		Serial_printf("  %c%4i  %-16s  %s\n", marker, entry.number, saved_text, entry.name);
	}

	if (project_index.is_overflowed())
		Serial_printf("  (more than %u projects: the list is cut short)\n", PROJECT_INDEX_CAPACITY);

	Serial_printf("Loaded project: %i, lowest free number: %i\n", project->getProjectNumber(), project_index.lowest_free());
}
