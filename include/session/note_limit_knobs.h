#pragma once

// The note-limit knobs, Low · High · Mode, as one group. Every knob page that shows note limits uses
// this, so they look and work the same everywhere, and changing them means changing this file.
//
// Works for anything with "Lowest note" / "Highest note" Parameters and get/setLowestNoteMode() /
// get/setHighestNoteMode(): behaviours with note limits, and seqlib's MIDINoteOutput.

#include "Config.h"

#ifdef ENABLE_PARAMETERS

#include "session/lane_knobs.h"
#include "session/note_limit_modes.h"
#include "session/parameter_knob.h"

class NoteLimitKnobs {
public:
	static constexpr uint8_t knob_count = 3;

	ParameterKnob* lowest = nullptr;
	ParameterKnob* highest = nullptr;
	FunctionKnob* modes = nullptr;

	// Parameters exist once setup is done, so call this on first use, not in a constructor.
	template<class Target>
	void build(Target* target, ParameterList* parameters, const char* owner_label) {
		this->lowest = make_note_knob(find_parameter(parameters, "Lowest note"), "Lowest note", owner_label);
		this->highest = make_note_knob(find_parameter(parameters, "Highest note"), "Highest note", owner_label);
		this->modes = make_note_limit_modes_knob(target, "Limits", owner_label);
	}

	// Low · High · Mode into the first three of `slots`, e.g. the start of a row. Freezing a lane
	// holds what it generates, not where its notes may go, so these keep working while frozen.
	void place(LaneKnob* slots) const {
		if (slots == nullptr)
			return;
		place_knob(slots[0], this->lowest, "Low");
		place_knob(slots[1], this->highest, "High");
		place_knob(slots[2], this->modes, "Mode");
	}

private:
	static ParameterKnob* make_note_knob(FloatParameter* parameter, const char* label, const char* owner_label) {
		if (parameter == nullptr)
			return nullptr;
		// one step per note, so the ring isn't pushed back between notes
		return new ParameterKnob(parameter, label, owner_label, whole_number_step(parameter));
	}

	template<class Knob>
	static void place_knob(LaneKnob& slot, Knob* knob, const char* short_label) {
		if (knob == nullptr)
			return;
		slot = LaneKnob(knob, knob, short_label);
		slot.frozen_with_lane = false;
	}
};

#endif
