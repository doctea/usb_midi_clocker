// Host test for include/legacy_names.h and include/legacy_name_matcher.h (no firmware needed):
//   g++ -std=c++11 -Wall -Wextra -I include test/native/legacy_names_test.cpp -o legacy_names_test && ./legacy_names_test

#include <cassert>
#include <cstdio>
#include <string>
#include "legacy_name_matcher.h"

static bool used[legacy_names_count];

static std::string renamed(const char* line, size_t size = 512) {
	char out[512];
	if (!LegacyNameMatcher::rename_line(line, out, size, legacy_names, legacy_names_count, used))
		return "(unchanged)";
	// what it writes must not be an old name itself, or saving again would never be enough
	char again[512];
	assert(!LegacyNameMatcher::rename_line(out, again, sizeof(again), legacy_names, legacy_names_count, used));
	return out;
}

static void check(const char* line, const char* expected) {
	const std::string got = renamed(line);
	if (got != expected)
		printf("%s\n  got      %s\n  expected %s\n", line, got.c_str(), expected);
	assert(got == expected);
}

int main() {
	// outputs: as part of a path, as a value, and as matrix sources
	check("Behaviours~Acid~Outputs~Acid_2~MIDI Channel=2", "Behaviours~Acid~Outputs~Acid Out B~MIDI Channel=2");
	check("x~TM Pattern 1~output=TuringMachine_4\r", "x~TM Pattern 1~output=TM Out D\r");
	check("midi_matrix~FlexiArp Ch3~CV Output 1 A~connection=x", "midi_matrix~Flexi Out C~CV Output 1 A~connection=x");
	check("midi_matrix~TuringMachine All~targets=a;b", "midi_matrix~TM All~targets=a;b");
	// pattern numbers go up by one, but only when they still count from 0
	check("x~TM Pattern 1~TM 0 steps~v=1", "x~TM Pattern 1~TM 1 steps~v=1");
	check("x~TM Pattern 2~TM 1 steps~v=1", "x~TM Pattern 2~TM 2 steps~v=1");
	check("x~TM Pattern 1~TM 1 steps~v=1", "(unchanged)");
	check("x~pattern_9~Pattern 9 locked~v=1", "x~pattern_9~Pattern 10 locked~v=1");
	check("x~pattern_9~Pattern 10 locked~v=1", "(unchanged)");
	check("Acid Pattern 4~Acid 3 gate~v=1", "Acid Pattern 4~Acid 4 gate~v=1");
	// not old names
	check("x~Acid_5~v=1", "(unchanged)");
	check("x~Acid_0~v=1", "(unchanged)");
	check("x~Acid_12~v=1", "(unchanged)");
	check("x~My Acid_1~v=1", "(unchanged)");
	check("x~name=see~Acid_1", "(unchanged)");
	check("# Acid_1", "(unchanged)");
	check("", "(unchanged)");
	// too long for the buffer: left alone
	assert(renamed("Acid_1=1", 10) == "(unchanged)");
	assert(renamed("Acid_1=1", 13) == "Acid Out A=1");

	// only the entries used are marked
	for (bool& flag : used)
		flag = false;
	renamed("TuringMachine All=1");
	for (uint8_t index = 0; index < legacy_names_count; ++index)
		assert(used[index] == (std::string(legacy_names[index].old_name) == "TuringMachine All"));

	printf("legacy names: all passed\n");
	return 0;
}
