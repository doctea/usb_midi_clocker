#pragma once

// The note-limit Mode knob: what happens to notes outside low..high, at each end. Notes are either
// dropped or wrapped back in by octaves. One knob covers both ends:
//   0 = both drop, 1 = low wraps, 2 = high wraps, 3 = both wrap.
// Works for anything with get/setLowestNoteMode() and get/setHighestNoteMode(): behaviours and
// seqlib's MIDINoteOutput. Part of the shared note-limit knobs (session/note_limit_knobs.h).

#include <stdio.h>
#include "midi_helpers.h"
#include "session/function_knob.h"

static constexpr int note_limit_modes_count = 4;

inline int note_limit_modes_index(bool low_wraps, bool high_wraps) {
	int index = 0;
	if (low_wraps)
		index += 1;
	if (high_wraps)
		index += 2;
	return index;
}

// a knob value as a position, 0..3
inline int note_limit_modes_position(double value) {
	const int index = static_cast<int>(value + 0.5);
	if (index < 0)
		return 0;
	if (index >= note_limit_modes_count)
		return note_limit_modes_count - 1;
	return index;
}

inline bool note_limit_modes_low_wraps(int index) {
	return (index & 1) != 0;
}

inline bool note_limit_modes_high_wraps(int index) {
	return (index & 2) != 0;
}

inline void format_note_limit_modes(double value, char* buffer, size_t capacity) {
	static const char* const names[note_limit_modes_count] = {
		"lo drop, hi drop",
		"lo wrap, hi drop",
		"lo drop, hi wrap",
		"lo wrap, hi wrap"
	};
	if (
		buffer == nullptr
		|| capacity == 0
	)
		return;
	snprintf(buffer, capacity, "%s", names[note_limit_modes_position(value)]);
}

template<class Target>
double get_note_limit_modes(void* context) {
	Target* target = static_cast<Target*>(context);
	return note_limit_modes_index(
		target->getLowestNoteMode() == NOTE_LIMIT_MODE::TRANSPOSE,
		target->getHighestNoteMode() == NOTE_LIMIT_MODE::TRANSPOSE
	);
}

template<class Target>
void set_note_limit_modes(void* context, double value) {
	Target* target = static_cast<Target*>(context);
	const int index = note_limit_modes_position(value);

	NOTE_LIMIT_MODE lowest = NOTE_LIMIT_MODE::IGNORE;
	if (note_limit_modes_low_wraps(index))
		lowest = NOTE_LIMIT_MODE::TRANSPOSE;
	NOTE_LIMIT_MODE highest = NOTE_LIMIT_MODE::IGNORE;
	if (note_limit_modes_high_wraps(index))
		highest = NOTE_LIMIT_MODE::TRANSPOSE;

	target->setLowestNoteMode(lowest);
	target->setHighestNoteMode(highest);
}

template<class Target>
FunctionKnob* make_note_limit_modes_knob(Target* target, const char* label, const char* owner_label) {
	if (target == nullptr)
		return nullptr;
	FunctionKnob* knob = new FunctionKnob(
		label,
		owner_label,
		get_note_limit_modes<Target>,
		set_note_limit_modes<Target>,
		target,
		0,
		note_limit_modes_count - 1
	);
	knob->formatter = format_note_limit_modes;
	return knob;
}
