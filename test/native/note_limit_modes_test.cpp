// Host test for include/session/note_limit_modes.h, the note-limit Mode knob (no firmware needed):
//   g++ -std=c++11 -Wall -Wextra -I include -I ../my_libraries/foundling/include -isystem ../my_libraries/midihelpers/include test/native/note_limit_modes_test.cpp -o note_limit_modes_test && ./note_limit_modes_test

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "session/note_limit_modes.h"

static bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

// Stands in for a behaviour or a MIDINoteOutput: just the two modes, and how often each was set.
struct FakeTarget {
	NOTE_LIMIT_MODE lowest = NOTE_LIMIT_MODE::IGNORE;
	NOTE_LIMIT_MODE highest = NOTE_LIMIT_MODE::IGNORE;
	int lowest_sets = 0;
	int highest_sets = 0;

	NOTE_LIMIT_MODE getLowestNoteMode() { return lowest; }
	NOTE_LIMIT_MODE getHighestNoteMode() { return highest; }
	void setLowestNoteMode(NOTE_LIMIT_MODE mode) {
		lowest = mode;
		++lowest_sets;
	}
	void setHighestNoteMode(NOTE_LIMIT_MODE mode) {
		highest = mode;
		++highest_sets;
	}
};

static void four_positions_set_both_ends() {
	FakeTarget target;
	FunctionKnob* knob = make_note_limit_modes_knob(&target, "Limits", "Neutron");
	assert(knob != nullptr);
	assert(near(knob->minimum(*knob), 0.0));
	assert(near(knob->maximum(*knob), 3.0));
	assert(near(knob->step(*knob), 1.0));

	struct Expected {
		NOTE_LIMIT_MODE lowest;
		NOTE_LIMIT_MODE highest;
	};
	const Expected expected[note_limit_modes_count] = {
		{NOTE_LIMIT_MODE::IGNORE, NOTE_LIMIT_MODE::IGNORE},
		{NOTE_LIMIT_MODE::TRANSPOSE, NOTE_LIMIT_MODE::IGNORE},
		{NOTE_LIMIT_MODE::IGNORE, NOTE_LIMIT_MODE::TRANSPOSE},
		{NOTE_LIMIT_MODE::TRANSPOSE, NOTE_LIMIT_MODE::TRANSPOSE},
	};
	for (int position = 0; position < note_limit_modes_count; ++position) {
		assert(knob->set(*knob, position));
		assert(target.lowest == expected[position].lowest);
		assert(target.highest == expected[position].highest);
		// and the knob reads back where it was put
		assert(near(knob->get(*knob), position));
	}
	assert(target.lowest_sets == note_limit_modes_count);
	assert(target.highest_sets == note_limit_modes_count);
	delete knob;
}

static void reads_modes_set_elsewhere() {
	// e.g. changed from the menu: the knob shows it
	FakeTarget target;
	FunctionKnob* knob = make_note_limit_modes_knob(&target, "Limits", "Out 1");
	target.highest = NOTE_LIMIT_MODE::TRANSPOSE;
	assert(near(knob->get(*knob), 2.0));
	target.lowest = NOTE_LIMIT_MODE::TRANSPOSE;
	assert(near(knob->get(*knob), 3.0));
	delete knob;
}

static void out_of_range_is_clamped() {
	FakeTarget target;
	FunctionKnob* knob = make_note_limit_modes_knob(&target, "Limits", "Out 1");
	knob->set(*knob, 9.0);
	assert(target.lowest == NOTE_LIMIT_MODE::TRANSPOSE);
	assert(target.highest == NOTE_LIMIT_MODE::TRANSPOSE);
	knob->set(*knob, -2.0);
	assert(target.lowest == NOTE_LIMIT_MODE::IGNORE);
	assert(target.highest == NOTE_LIMIT_MODE::IGNORE);
	// in between knob steps: the nearest position
	assert(note_limit_modes_position(1.4) == 1);
	assert(note_limit_modes_position(1.6) == 2);
	delete knob;
}

static void flash_text() {
	FakeTarget target;
	FunctionKnob* knob = make_note_limit_modes_knob(&target, "Limits", "Neutron");
	char text[32];
	const char* const expected[note_limit_modes_count] = {
		"lo drop, hi drop",
		"lo wrap, hi drop",
		"lo drop, hi wrap",
		"lo wrap, hi wrap",
	};
	for (int position = 0; position < note_limit_modes_count; ++position) {
		knob->format_value(*knob, position, text, sizeof(text));
		assert(strcmp(text, expected[position]) == 0);
	}
	knob->format_value(*knob, 7.0, text, sizeof(text));
	assert(strcmp(text, "lo wrap, hi wrap") == 0);
	assert(strcmp(knob->get_direct_control_host_label(), "Neutron") == 0);
	assert(strcmp(knob->label, "Limits") == 0);
	delete knob;
}

static void no_target_no_knob() {
	FakeTarget* none = nullptr;
	assert(make_note_limit_modes_knob(none, "Limits", "Out 1") == nullptr);
}

int main() {
	four_positions_set_both_ends();
	reads_modes_set_elsewhere();
	out_of_range_is_clamped();
	flash_text();
	no_target_no_knob();
	printf("note_limit_modes_test: all passed\n");
	return 0;
}
