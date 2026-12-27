#pragma once

// Serial console commands for project management (called from debug_console.h).

#include <shared_debug.h>
#include "project.h"
#include "project_index.h"

inline void print_project_console_help() {
	Serial_println("    projects - Rescan the SD card and list saved projects with their names and last-saved dates");
	Serial_println("    name [text] - Show the loaded project's name, or change it (up to 23 characters)");
	Serial_println("    save all [store|anyway] - Save the loaded project (with its clips) and the system settings");
	Serial_println("    save new [store|anyway] - Save everything as a new song, to the lowest unused number, and switch to it");
	Serial_println("      (if lanes have tweaks not stored in their pads: store = store them first, anyway = save without)");
	Serial_println("    newsong - Start a new empty song: lowest unused number, startup settings, no clips, saved with a new name");
	Serial_println("      (the loaded project isn't saved first)");
	Serial_println("    import proj <number> [clips] - Copy another project's settings into this one, without switching to it;");
	Serial_println("      add `clips` to replace the clips too. Nothing is saved until you save");
}

// import proj <number> [clips]: arrives as "proj" and "<number> [clips]"
inline void execute_import_console_command(const char *what, const char *rest) {
	const char *usage = "Usage: import proj <number> [clips]";
	if (strcmp(what, "proj") != 0) {
		Serial_println(usage);
		return;
	}

	char number_text[16] = "";
	char option[16] = "";
	const int words = sscanf(rest, "%15s %15s", number_text, option);
	if (
		words < 1
		|| number_text[0] < '0'
		|| number_text[0] > '9'
	) {
		Serial_println(usage);
		return;
	}
	const bool with_clips = words == 2 && strcmp(option, "clips") == 0;
	if (
		words == 2
		&& !with_clips
	) {
		Serial_println(usage);
		return;
	}

	const int from_project = atoi(number_text);
	if (from_project == project->getProjectNumber()) {
		Serial_printf("Project %i is the loaded project: use `load proj %i` to reload it\n", from_project, from_project);
		return;
	}

	if (!project->import_project_settings(from_project, with_clips)) {
		Serial_printf("Import from project %i failed\n", from_project);
		return;
	}

	// with `clips`, what happened to them is logged above ("Clips: loaded ..." or "... clips are kept")
	if (!with_clips) {
		Serial_println("Clips kept (add `clips` to replace them too)");
	}
	Serial_printf(
		"Imported project %i's settings into project %i. Not saved: `save all` to keep them\n",
		from_project,
		project->getProjectNumber()
	);
}

// Whether to go ahead with a save, given the option typed after it. With unstored tweaks
// and no option, says what to type and doesn't save.
inline bool project_console_save_choice(const char *command, const char *option, bool &store_tweaks) {
	store_tweaks = strcmp(option, "store") == 0;
	if (store_tweaks || strcmp(option, "anyway") == 0) return true;

	const uint8_t unstored = project->unstored_tweak_lanes();
	if (unstored == 0) return true;

	Serial_printf(
		"%u lanes have tweaks not stored in their pads, which a reload would lose.\n"
		"Type `%s store` to store them first, or `%s anyway` to save without them.\n",
		(unsigned)unstored,
		command,
		command
	);
	return false;
}

// save all [store|anyway]
inline void execute_save_all_console_command(const char *option) {
	bool store_tweaks = false;
	if (!project_console_save_choice("save all", option, store_tweaks)) return;

	project->save_everything(store_tweaks);
}

// save new [store|anyway]: as "save all", but to the lowest unused number, with a new name
inline void execute_save_new_console_command(const char *option) {
	bool store_tweaks = false;
	if (!project_console_save_choice("save new", option, store_tweaks)) return;

	const int saved_to = project->save_everything_to_new(store_tweaks);
	if (saved_to < 0) {
		Serial_println("Save everything to new project FAILED");
		return;
	}
	Serial_printf(
		"Saved everything to new project %i (%s), now loaded\n",
		saved_to,
		project_index.name_of(saved_to)
	);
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

// newsong: the same as the menu's "New empty song"
inline void execute_new_song_console_command() {
	const int number = project->start_new_project();
	if (number < 0) {
		Serial_println("Couldn't start a new song");
		return;
	}
	Serial_printf("Now on new song %i (%s)\n", number, project_index.name_of(number));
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
