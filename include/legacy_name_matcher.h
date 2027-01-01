#pragma once

// Changes old names to new ones in one line of a saved file. The list, and how names are written, is in
// legacy_names.h. No firmware needed: tested by test/native/legacy_names_test.cpp.

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "legacy_names.h"

class LegacyNameMatcher {
public:
	// Writes line to out with its old names changed, and marks each list entry it used in used[].
	// False if there was nothing to change, or it didn't fit.
	static bool rename_line(const char* line, char* out, size_t out_size, const LegacyName* names, uint8_t names_count, bool* used) {
		if (line[0] == '#')
			return false;
		bool changed = false;
		bool in_value = false;
		bool name_starts_here = true;
		size_t length = 0;
		while (*line != '\0') {
			if (name_starts_here) {
				name_starts_here = false;
				uint8_t which = 0;
				int number = 0;
				const size_t old_length = find(line, names, names_count, which, number);
				if (old_length > 0) {
					if (!append_name(names[which].new_name, number, out, out_size, length))
						return false;
					line += old_length;
					used[which] = true;
					changed = true;
					continue;
				}
			}
			if (length + 1 >= out_size)
				return false;
			// a name starts after each ~, and the value after the first =
			if (!in_value) {
				in_value = *line == '=';
				name_starts_here = in_value || *line == '~';
			}
			out[length++] = *line++;
		}
		if (length >= out_size)
			return false;
		out[length] = '\0';
		return changed;
	}

private:
	static bool is_digit(char c) {
		return c >= '0' && c <= '9';
	}

	static bool is_end_of_name(char c) {
		return c == '\0' || c == '~' || c == '=' || c == '\r' || c == '\n';
	}

	// how much of text is an old name (0 if none), and which one
	static size_t find(const char* text, const LegacyName* names, uint8_t names_count, uint8_t& which, int& number) {
		for (uint8_t index = 0; index < names_count; ++index) {
			const size_t length = match(names[index].old_name, text, number);
			if (length == 0 || number >= names[index].how_many)
				continue;
			which = index;
			return length;
		}
		return 0;
	}

	// number counts from 0, whichever way the name shows it
	static size_t match(const char* name, const char* text, int& number) {
		const char* start = text;
		bool have_number = false;
		number = 0;
		while (*name != '\0') {
			if (name[0] == '*' && name[1] == '\0')
				return text - start;
			if (*name != '{') {
				if (*name++ != *text++)
					return 0;
				continue;
			}

			int found = 0;
			if (name[1] == 'A') {
				if (*text < 'A' || *text > 'Z')
					return 0;
				found = *text++ - 'A';
			} else {
				if (!is_digit(*text))
					return 0;
				while (is_digit(*text) && found < 1000)
					found = found * 10 + (*text++ - '0');
				if (name[1] == '1')
					--found;
			}
			if (found < 0 || (have_number && found != number))
				return 0;
			number = found;
			have_number = true;
			name += 3;
		}
		if (!is_end_of_name(*text))
			return 0;
		return text - start;
	}

	static bool append_name(const char* name, int number, char* out, size_t out_size, size_t& length) {
		while (*name != '\0' && *name != '*') {
			char piece[12] = { *name, '\0' };
			if (*name == '{') {
				if (name[1] == 'A')
					snprintf(piece, sizeof(piece), "%c", 'A' + number);
				else
					snprintf(piece, sizeof(piece), "%i", number + (name[1] - '0'));
				name += 2;
			}
			++name;
			const size_t piece_length = strlen(piece);
			if (length + piece_length >= out_size)
				return false;
			memcpy(out + length, piece, piece_length);
			length += piece_length;
		}
		return true;
	}
};
