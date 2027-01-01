#pragma once

// Display- and SD-independent part of the project index: which project numbers
// have been saved, when, and their names. Kept free of Arduino dependencies so it can be
// tested on a host compiler (test/native/project_index_test.cpp).
// The SD scan that fills it is in include/project_index.h.

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#ifndef PROJECT_INDEX_CAPACITY
	#define PROJECT_INDEX_CAPACITY 128
#endif

// the RTC isn't set if a file's date is earlier than this
#define PROJECT_INDEX_EARLIEST_YEAR 2020

// when a project's settings file was last written, from the SD card's file date
struct ProjectSavedTime {
	uint16_t year = 0;      // 0 = unknown
	uint8_t month = 0;      // 1-12
	uint8_t day = 0;
	uint8_t hour = 0;
	uint8_t minute = 0;

	bool known() const { return year >= PROJECT_INDEX_EARLIEST_YEAR; }
};

// longest project name, plus the terminator
#define PROJECT_NAME_SIZE 24

struct ProjectIndexEntry {
	int16_t number = -1;
	ProjectSavedTime saved;
	char name[PROJECT_NAME_SIZE] = "";      // empty = no name
};

// Copies a name up to the first line end, leaving out anything unprintable and
// any spaces at either end, and cutting it to fit.
inline void clean_project_name(const char *input, char *output, size_t size) {
	if (size == 0) return;

	size_t length = 0;
	for (const char *p = input ; *p != '\0' && *p != '\r' && *p != '\n' && length + 1 < size ; ++p) {
		if (*p < ' ' || *p > '~') continue;
		if (*p == ' ' && length == 0) continue;

		output[length] = *p;
		length++;
	}
	while (length > 0 && output[length - 1] == ' ')
		length--;
	output[length] = '\0';
}

// A word pair like "blue-otter", chosen by the seed. At most 15 characters (6 + '-' + 8),
// which is what fits beside the number in the project list.
inline void generate_project_name(uint32_t seed, char *output, size_t size) {
	static const char *const adjectives[32] = {
		"amber", "blue", "bold", "brave", "bright", "calm", "copper", "cosmic",
		"dusty", "fuzzy", "gentle", "golden", "green", "hidden", "humble", "icy",
		"jolly", "lucky", "mellow", "misty", "neon", "odd", "purple", "quiet",
		"rusty", "silver", "sleepy", "slow", "solar", "velvet", "warm", "wild"
	};
	static const char *const nouns[32] = {
		"badger", "beacon", "canyon", "cedar", "comet", "coral", "falcon", "fern",
		"forest", "fox", "glacier", "harbour", "heron", "island", "lantern", "maple",
		"meadow", "moth", "mountain", "nebula", "ocean", "otter", "owl", "pebble",
		"planet", "raven", "river", "signal", "thunder", "tiger", "valley", "whale"
	};

	// spread the seed out, so that neighbouring seeds give unrelated pairs
	const uint32_t mixed = seed * 2654435761u;
	snprintf(output, size, "%s-%s", adjectives[mixed >> 27], nouns[(mixed >> 22) & 31]);
}

// "2026-12-13 14:32", or just "2026-12-13" without the time; "no date" if the RTC wasn't set
inline void format_project_saved(
	const ProjectSavedTime &saved,
	char *output,
	size_t size,
	bool with_time = true
) {
	if (size == 0) return;

	if (!saved.known() || saved.month < 1 || saved.month > 12) {
		snprintf(output, size, "no date");
		return;
	}

	if (with_time) {
		snprintf(
			output,
			size,
			"%u-%02u-%02u %02u:%02u",
			saved.year,
			saved.month,
			saved.day,
			saved.hour,
			saved.minute
		);
	} else {
		snprintf(output, size, "%u-%02u-%02u", saved.year, saved.month, saved.day);
	}
}

// Moves p past text if it starts there, ignoring case (text is lower case); false if it doesn't
inline bool skip_text_ignoring_case(const char *&p, const char *text) {
	for (; *text != '\0'; ++p, ++text) {
		char c = *p;
		if (c >= 'A' && c <= 'Z')
			c = c - 'A' + 'a';
		if (c != *text)
			return false;
	}
	return true;
}

// "<prefix><number><suffix>", ignoring case -> number; anything else -> -1.
// eg ("sequence3.txt", "sequence", ".txt") -> 3. prefix and suffix are lower case.
inline int parse_numbered_name(const char *name, const char *prefix, const char *suffix) {
	if (name == nullptr) return -1;

	const char *p = name;
	if (!skip_text_ignoring_case(p, prefix)) return -1;
	if (*p < '0' || *p > '9') return -1;

	long number = 0;
	for (; *p >= '0' && *p <= '9'; ++p) {
		number = number * 10 + (*p - '0');
		if (number > INT16_MAX) return -1;
	}
	if (!skip_text_ignoring_case(p, suffix)) return -1;
	if (*p != '\0') return -1;
	return (int)number;
}

// "project12" -> 12; anything else (eg "project", "project1a", "clips") -> -1
inline int parse_project_folder_name(const char *name) {
	return parse_numbered_name(name, "project", "");
}

// The saved projects, kept sorted by number.
class ProjectIndexCore {
	public:
		void clear() {
			entry_count = 0;
			overflowed = false;
			++generation_count;
		}

		uint16_t count() const { return entry_count; }
		const ProjectIndexEntry &at(uint16_t index) const { return entries[index]; }

		// true if more projects were found than fit; lowest_free() may then be wrong
		bool is_overflowed() const { return overflowed; }

		// changes whenever the contents change, so a list can tell when to redraw
		uint32_t generation() const { return generation_count; }

		// index of the entry for this number, or -1
		int find(int number) const {
			for (uint16_t i = 0 ; i < entry_count ; i++) {
				if (entries[i].number == number)
					return i;
			}
			return -1;
		}

		bool contains(int number) const { return find(number) >= 0; }

		// this project's name; empty if it has none, or isn't saved
		const char *name_of(int number) const {
			const int index = find(number);
			if (index < 0) return "";

			return entries[index].name;
		}

		bool is_name_used(const char *name) const {
			for (uint16_t i = 0 ; i < entry_count ; i++) {
				if (strcmp(entries[i].name, name) == 0)
					return true;
			}
			return false;
		}

		// false if there's no such project
		bool set_name(int number, const char *name) {
			const int index = find(number);
			if (index < 0) return false;

			char cleaned[PROJECT_NAME_SIZE];    // name may be one of our own entries
			clean_project_name(name, cleaned, sizeof(cleaned));
			memcpy(entries[index].name, cleaned, sizeof(cleaned));
			++generation_count;
			return true;
		}

		// a generated name that no project has yet (or the last one tried, if we're unlucky)
		void generate_unused_name(uint32_t seed, char *output, size_t size) const {
			static const uint8_t MAX_ATTEMPTS = 32;
			for (uint8_t attempt = 0 ; attempt < MAX_ATTEMPTS ; attempt++) {
				generate_project_name(seed + attempt, output, size);
				if (!is_name_used(output)) return;
			}
		}

		// adds the project, without a name; or updates its date if it's already there
		bool set(int number, const ProjectSavedTime &saved) {
			if (number < 0 || number > INT16_MAX) return false;

			const int existing = find(number);
			if (existing >= 0) {
				entries[existing].saved = saved;
				++generation_count;
				return true;
			}
			if (entry_count >= PROJECT_INDEX_CAPACITY) {
				overflowed = true;
				return false;
			}

			// insert in number order
			uint16_t position = entry_count;
			while (position > 0 && entries[position - 1].number > number) {
				entries[position] = entries[position - 1];
				position--;
			}
			entries[position].number = (int16_t)number;
			entries[position].saved = saved;
			entries[position].name[0] = '\0';
			entry_count++;
			++generation_count;
			return true;
		}

		bool remove(int number) {
			const int existing = find(number);
			if (existing < 0) return false;

			for (uint16_t i = existing ; i + 1 < entry_count ; i++)
				entries[i] = entries[i + 1];
			entry_count--;
			++generation_count;
			return true;
		}

		// the lowest project number that hasn't been saved
		int lowest_free() const {
			int expected = 0;
			for (uint16_t i = 0 ; i < entry_count ; i++) {
				if (entries[i].number != expected)
					return expected;
				expected++;
			}
			return expected;
		}

	protected:
		ProjectIndexEntry entries[PROJECT_INDEX_CAPACITY];
		uint16_t entry_count = 0;
		bool overflowed = false;
		uint32_t generation_count = 0;
};
