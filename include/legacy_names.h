#pragma once

// Old names in saved files, and what they are called now.
//
// Settings are saved under their names, so renaming something would lose it from older files. List the
// old name here and it is changed to the new one as the file loads. Saving again writes the new names.
//
// To see which of these are still needed, load your projects and snapshots, then use the `legacynames`
// console command. Delete a line once no file you care about uses it.
//
// Each name is matched whole, against part of a saved line: "a~b~setting=value". It can span several parts.
//   {0}  a number counting from 0     {1}  the same one, counting from 1     {A}  the same one, as a letter
//   *    at the end: whatever follows is kept
// "how many" is how many numbers the line covers (1 if it has none).

#include <stdint.h>

struct LegacyName {
	const char* old_name;
	const char* new_name;
	uint8_t how_many;
};

static const LegacyName legacy_names[] = {
	// old name                         new name                            how many

	// December 2026: outputs got letters
	{ "Acid_{1}",                       "Acid Out {A}",                     4 },
	{ "Acid Ch{1}",                     "Acid Out {A}",                     4 },
	{ "TuringMachine_{1}",              "TM Out {A}",                       4 },
	{ "TuringMachine Ch{1}",            "TM Out {A}",                       4 },
	{ "TuringMachine All",              "TM All",                           1 },
	{ "FlexiArp Ch{1}",                 "Flexi Out {A}",                    4 },
	{ "FlexiArp All",                   "Flexi All",                        1 },

	// December 2026: patterns count from 1
	{ "Acid Pattern {1}~Acid {0} *",    "Acid Pattern {1}~Acid {1} *",      4 },
	{ "TM Pattern {1}~TM {0} *",        "TM Pattern {1}~TM {1} *",          4 },
	{ "pattern_{0}~Pattern {0} *",      "pattern_{0}~Pattern {1} *",        20 },	// EucDrums and FlexiArp
};

static const uint8_t legacy_names_count = sizeof(legacy_names) / sizeof(legacy_names[0]);

// Starts renaming as files load. Call before anything is loaded.
void setup_legacy_names();

// Call after loading something, eg "project 3": if it used old names, says so in the message log.
void legacy_names_loaded(const char* what);

// ---- serial console ----
void print_legacy_names_console_help();
void execute_legacy_names_console_command();
