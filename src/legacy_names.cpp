#include <Arduino.h>
#include "Config.h"

#include "legacy_name_matcher.h"

#include <shared_debug.h>
#include "menu_message_log.h"

#ifdef ENABLE_STORAGE
	#include "saveloadlib.h"
#endif

static bool used_by_this_load[legacy_names_count] = {};
static char last_used_by[legacy_names_count][24] = {};		// "" if not used since startup

#ifdef ENABLE_STORAGE
	static bool rename_saved_line(const char* line, char* out, size_t out_size) {
		return LegacyNameMatcher::rename_line(line, out, out_size, legacy_names, legacy_names_count, used_by_this_load);
	}
#endif

void setup_legacy_names() {
	#ifdef ENABLE_STORAGE
		sl_set_line_renamer(rename_saved_line);
	#endif
}

void legacy_names_loaded(const char* what) {
	bool any_used = false;
	for (uint8_t index = 0; index < legacy_names_count; ++index) {
		if (!used_by_this_load[index])
			continue;
		used_by_this_load[index] = false;
		any_used = true;
		snprintf(last_used_by[index], sizeof(last_used_by[index]), "%s", what);
	}
	if (!any_used)
		return;
	messages_log_add_fmt("Old names in %s: save it again", what);
	Serial_printf("%s uses old names: save it again to update it (`legacynames` lists them)\n", what);
}

void print_legacy_names_console_help() {
	Serial_println("    legacynames - List the old names still accepted in saved files, and what used them since startup");
}

void execute_legacy_names_console_command() {
	Serial_println("Old names accepted in saved files (the list is in include/legacy_names.h):");
	for (uint8_t index = 0; index < legacy_names_count; ++index) {
		const char* used_by = last_used_by[index];
		if (used_by[0] == '\0')
			used_by = "-";
		Serial_printf(
			"  %-30s -> %-30s last used by: %s\n",
			legacy_names[index].old_name,
			legacy_names[index].new_name,
			used_by
		);
	}
	Serial_println("Only counts files loaded since startup. Load a project and each of its snapshots to check them.");
}
