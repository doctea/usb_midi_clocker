#pragma once

// Serial console commands for project management (called from debug_console.h).

#include <shared_debug.h>
#include "project.h"
#include "project_index.h"
#include "project_backup.h"
#include "starter_defaults.h"

inline void print_project_console_help() {
	Serial_println("    projects - Rescan the SD card and list saved projects with their names and last-saved dates");
	Serial_println("    name [text] - Show the loaded project's name, or change it (up to 23 characters)");
	Serial_println("    save all [store|project|without] - Save the loaded project (with its clips) and the system settings");
	Serial_println("    save new [store|project|without] - Save everything as a new song, to the lowest unused number, and switch to it");
	Serial_println("      (tweaks not stored anywhere: store = in the playing clips and scene, project = in the project, without = not saved)");
	Serial_println("    newsong [random] - Start a new empty song: lowest unused number, startup settings, no clips, saved with a new name. random: with a random chord progression");
	Serial_println("      (the loaded project isn't saved first)");
	Serial_println("    diff project [number] - What changed in the last save: its settings and modulation against the previous version's");
	Serial_println("    backup project [number] - Copy a project's files, as last saved, to an unused number, named \"<name> bak\".");
	Serial_println("      Doesn't switch to it. Load that number to get the old version back");
	Serial_println("    restore project [number] - Bring back the version the last save replaced, and load it if it's the loaded project.");
	Serial_println("      Only the last one is kept. Restoring again undoes it. Snapshots and loops aren't changed");
	Serial_println("    clear project - Put what's playing back to startup settings: no clips, no scene modulation. Files aren't touched:");
	Serial_println("      `load proj <number>` brings the song back, but saving now would replace it with the empty one");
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
inline bool project_console_save_choice(const char *command, const char *option, SaveTweaks &tweaks) {
	tweaks = SaveTweaks::TO_PROJECT;
	if (strcmp(option, "store") == 0) {
		tweaks = SaveTweaks::STORE;
		return true;
	}
	if (strcmp(option, "project") == 0) return true;
	if (strcmp(option, "without") == 0) {
		tweaks = SaveTweaks::LEAVE_OUT;
		return true;
	}
	if (option[0] != '\0') {
		Serial_printf("Not saved: '%s' isn't store, project or without\n", option);
		return false;
	}

	const unsigned lanes = project->unstored_tweak_lanes();
	const unsigned modulation = project->unstored_tweak_modulation();
	if (lanes == 0 && modulation == 0) return true;

	Serial_printf("Not saved yet: tweaks on %u lanes and to %u modulation settings aren't stored anywhere.\n", lanes, modulation);
	Serial_printf("  %s store   - keep them in the playing clips and scene\n", command);
	Serial_printf("  %s project - keep them in the project, underneath the clips and scenes\n", command);
	Serial_printf("  %s without - don't save them\n", command);
	return false;
}

// save proj <number> [store|project|without]: without the system settings
inline void execute_save_project_console_command(const char *arguments) {
	const int number = atoi(arguments);
	if (
		number < 0
		|| !isdigit((unsigned char)arguments[0])
	) {
		Serial_printf("Invalid project number: %s\n", arguments);
		return;
	}
	const char *option = strchr(arguments, ' ');
	if (option == nullptr)
		option = "";
	while (*option == ' ')
		++option;

	char command[24];
	snprintf(command, sizeof(command), "save proj %i", number);
	SaveTweaks tweaks;
	if (!project_console_save_choice(command, option, tweaks)) return;

	Serial_printf("Saving project settings to slot %i...\n", number);
	project->save_project_settings(number, true, tweaks);
}

// save all [store|project|without]
inline void execute_save_all_console_command(const char *option) {
	SaveTweaks tweaks;
	if (!project_console_save_choice("save all", option, tweaks)) return;

	project->save_everything(tweaks);
}

// save new [store|project|without]: as "save all", but to the lowest unused number, with a new name
inline void execute_save_new_console_command(const char *option) {
	SaveTweaks tweaks;
	if (!project_console_save_choice("save new", option, tweaks)) return;

	const int saved_to = project->save_everything_to_new(tweaks);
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

// newsong [random]: the same as the menu's "New empty song", or "New song (randomise)"
inline void execute_new_song_console_command(const char *option) {
	int number = -1;
	if (strcmp(option, "random") == 0)
		number = start_new_randomised_song();
	else
		number = project->start_new_project();
	if (number < 0) {
		Serial_println("Couldn't start a new song");
		return;
	}
	Serial_printf("Now on new song %i (%s)\n", number, project_index.name_of(number));
}

// backup project [number]: the loaded project if no number is given
inline void execute_backup_console_command(const char *what, const char *number_text) {
	if (
		strcmp(what, "project") != 0
		|| (number_text[0] != '\0' && !isdigit((unsigned char)number_text[0]))
	) {
		Serial_println("Usage: backup project [number]");
		return;
	}
	int number = project->getProjectNumber();
	if (number_text[0] != '\0')
		number = atoi(number_text);

	const int backup_number = backup_project(number);
	if (backup_number < 0) return;

	Serial_printf(
		"Project %i, as last saved, is now also project %i (%s). Still on project %i\n",
		number,
		backup_number,
		project_index.name_of(backup_number),
		project->getProjectNumber()
	);
}

// diff project [number]: the loaded project if no number is given
inline void execute_diff_console_command(const char *what, const char *number_text) {
	if (
		strcmp(what, "project") != 0
		|| (number_text[0] != '\0' && !isdigit((unsigned char)number_text[0]))
	) {
		Serial_println("Usage: diff project [number]");
		return;
	}
	int number = project->getProjectNumber();
	if (number_text[0] != '\0')
		number = atoi(number_text);
	print_project_differences(number);
}

// restore project [number]: the loaded project if no number is given
inline void execute_restore_console_command(const char *what, const char *number_text) {
	if (
		strcmp(what, "project") != 0
		|| (number_text[0] != '\0' && !isdigit((unsigned char)number_text[0]))
	) {
		Serial_println("Usage: restore project [number]");
		return;
	}
	int number = project->getProjectNumber();
	if (number_text[0] != '\0')
		number = atoi(number_text);

	if (!restore_previous_project(number)) return;

	Serial_printf("Project %i is back to its previous version. The same command again undoes this\n", number);
	if (number == project->getProjectNumber())
		project->loadProjectNumber(number);
}

// clear project: empties what's playing, without touching the SD card
inline void execute_clear_console_command(const char *what) {
	if (strcmp(what, "project") != 0) {
		Serial_println("Usage: clear project (for scenes' modulation: scene clear <1-10|all>)");
		return;
	}
	if (!project->clear_live_project()) {
		Serial_println("Couldn't clear the project");
		return;
	}
	const int number = project->getProjectNumber();
	Serial_printf("Project %i's files are untouched: `load proj %i` brings it back\n", number, number);
	Serial_printf("Don't save now unless you want project %i to be empty\n", number);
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
