// Host test for include/project_index_core.h, the saved-projects index (no firmware needed):
//   g++ -std=c++11 -Wall -Wextra -I include test/native/project_index_test.cpp -o project_index_test && ./project_index_test

#include <cassert>
#include <cstdio>
#include <cstring>
#include "project_index_core.h"

static ProjectSavedTime make_time(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute) {
	ProjectSavedTime saved;
	saved.year = year;
	saved.month = month;
	saved.day = day;
	saved.hour = hour;
	saved.minute = minute;
	return saved;
}

static void lowest_free_fills_gaps() {
	ProjectIndexCore index;
	assert(index.lowest_free() == 0);

	ProjectSavedTime saved;
	index.set(0, saved);
	index.set(1, saved);
	index.set(3, saved);
	assert(index.lowest_free() == 2);

	index.set(2, saved);
	assert(index.lowest_free() == 4);

	// project 0 missing: 0 is free even though higher ones exist
	ProjectIndexCore no_zero;
	no_zero.set(5, saved);
	no_zero.set(1, saved);
	assert(no_zero.lowest_free() == 0);
}

static void entries_stay_sorted_and_unique() {
	ProjectIndexCore index;
	ProjectSavedTime saved;
	index.set(7, saved);
	index.set(2, saved);
	index.set(9, saved);
	index.set(2, make_time(2026, 12, 13, 9, 5));    // update, not a second entry

	assert(index.count() == 3);
	assert(index.at(0).number == 2);
	assert(index.at(1).number == 7);
	assert(index.at(2).number == 9);
	assert(index.at(0).saved.day == 13);

	assert(index.remove(7));
	assert(!index.remove(7));
	assert(index.count() == 2);
	assert(index.at(1).number == 9);
	assert(index.lowest_free() == 0);

	assert(!index.set(-1, saved));
}

static void generation_changes_with_contents() {
	ProjectIndexCore index;
	ProjectSavedTime saved;
	const uint32_t before = index.generation();
	index.set(1, saved);
	const uint32_t after_set = index.generation();
	assert(after_set != before);
	index.remove(1);
	assert(index.generation() != after_set);
}

static void overflow_is_reported() {
	ProjectIndexCore index;
	ProjectSavedTime saved;
	for (int i = 0 ; i < PROJECT_INDEX_CAPACITY ; i++)
		assert(index.set(i, saved));
	assert(!index.is_overflowed());
	assert(index.lowest_free() == PROJECT_INDEX_CAPACITY);

	assert(!index.set(PROJECT_INDEX_CAPACITY + 5, saved));
	assert(index.is_overflowed());
	assert(index.count() == PROJECT_INDEX_CAPACITY);

	index.clear();
	assert(!index.is_overflowed());
	assert(index.count() == 0);
}

static void folder_names_parse() {
	assert(parse_project_folder_name("project0") == 0);
	assert(parse_project_folder_name("project12") == 12);
	assert(parse_project_folder_name("PROJECT3") == 3);
	assert(parse_project_folder_name("project") == -1);
	assert(parse_project_folder_name("project1a") == -1);
	assert(parse_project_folder_name("projects") == -1);
	assert(parse_project_folder_name("system.txt") == -1);
	assert(parse_project_folder_name("proj") == -1);
	assert(parse_project_folder_name("") == -1);
	assert(parse_project_folder_name(nullptr) == -1);
	assert(parse_project_folder_name("project99999999") == -1);

	assert(parse_numbered_name("sequence3.txt", "sequence", ".txt") == 3);
	assert(parse_numbered_name("SEQUENCE15.TXT", "sequence", ".txt") == 15);
	assert(parse_numbered_name("loop0.txt", "loop", ".txt") == 0);
	assert(parse_numbered_name("sequence.txt", "sequence", ".txt") == -1);
	assert(parse_numbered_name("sequence3.txt.bak", "sequence", ".txt") == -1);
	assert(parse_numbered_name("sequence3", "sequence", ".txt") == -1);
	assert(parse_numbered_name("sequence3.tx", "sequence", ".txt") == -1);
	assert(parse_numbered_name("loop3.txt", "sequence", ".txt") == -1);
	assert(parse_numbered_name("sequence3a.txt", "sequence", ".txt") == -1);
}

static void dates_format() {
	char text[32];

	format_project_saved(make_time(2026, 12, 13, 14, 5), text, sizeof(text));
	assert(strcmp(text, "2026-12-13 14:05") == 0);

	format_project_saved(make_time(2026, 1, 2, 0, 0), text, sizeof(text), false);
	assert(strcmp(text, "2026-01-02") == 0);

	// RTC never set: the SD card stamps 1980 or similar
	format_project_saved(make_time(1980, 1, 1, 0, 0), text, sizeof(text));
	assert(strcmp(text, "no date") == 0);

	format_project_saved(ProjectSavedTime(), text, sizeof(text));
	assert(strcmp(text, "no date") == 0);

	format_project_saved(make_time(2026, 13, 1, 0, 0), text, sizeof(text));
	assert(strcmp(text, "no date") == 0);

	// a short buffer is truncated, not overrun
	char tiny[5];
	format_project_saved(make_time(2026, 12, 13, 14, 5), tiny, sizeof(tiny));
	assert(strlen(tiny) == 4);
}

static void names_follow_their_project() {
	ProjectIndexCore index;
	ProjectSavedTime saved;
	index.set(5, saved);
	assert(index.set_name(5, "slow-comet"));
	assert(!index.set_name(6, "nobody"));
	assert(strcmp(index.name_of(6), "") == 0);

	// inserting before it moves it along; the new one has no name
	index.set(2, saved);
	assert(strcmp(index.name_of(2), "") == 0);
	assert(strcmp(index.name_of(5), "slow-comet") == 0);

	// saving again keeps the name
	index.set(5, make_time(2026, 12, 16, 9, 0));
	assert(strcmp(index.name_of(5), "slow-comet") == 0);

	// copying from another entry
	assert(index.set_name(2, index.name_of(5)));
	assert(strcmp(index.name_of(2), "slow-comet") == 0);

	// a removed project's name doesn't come back with its number
	index.remove(5);
	index.set(5, saved);
	assert(strcmp(index.name_of(5), "") == 0);
}

static void names_are_cleaned() {
	char name[PROJECT_NAME_SIZE];
	clean_project_name("  My song \r\nsecond line", name, sizeof(name));
	assert(strcmp(name, "My song") == 0);
	clean_project_name("a\tb\xff" "c", name, sizeof(name));
	assert(strcmp(name, "abc") == 0);
	clean_project_name("   ", name, sizeof(name));
	assert(strcmp(name, "") == 0);
	clean_project_name("abcdefghijklmnopqrstuvwxyz", name, sizeof(name));
	assert(strcmp(name, "abcdefghijklmnopqrstuvw") == 0);
}

static void generated_names_fit_and_avoid_used_ones() {
	ProjectIndexCore index;
	ProjectSavedTime saved;
	char name[PROJECT_NAME_SIZE];
	for (uint32_t seed = 0 ; seed < 100000 ; seed++) {
		generate_project_name(seed, name, sizeof(name));
		assert(strlen(name) <= 15);
		assert(strchr(name, '-') != nullptr);
	}

	// the same seed every time still gives each project its own name
	for (int i = 0 ; i < 20 ; i++) {
		index.generate_unused_name(1234, name, sizeof(name));
		assert(!index.is_name_used(name));
		index.set(i, saved);
		index.set_name(i, name);
	}
}

int main() {
	lowest_free_fills_gaps();
	entries_stay_sorted_and_unique();
	generation_changes_with_contents();
	overflow_is_reported();
	folder_names_parse();
	dates_format();
	names_follow_their_project();
	names_are_cleaned();
	generated_names_fit_and_avoid_used_ones();
	printf("project_index_test: all passed\n");
	return 0;
}
