#pragma once

// Device-knob pages a lane behaviour offers: up to 8 pages of 8 knobs, each knob editing one direct
// control (a setting's base value). The APC40 device knobs show the selected lane's current page.

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "direct_controls.h"
#include "session/knob_mapping.h"

// Something that can say why turning its knob isn't heard right now, e.g. a density knob while the
// master density is at x0.
class LaneKnobHoldSource {
public:
	virtual const char* knob_held_reason() const = 0;	// nullptr when turns are heard

protected:
	~LaneKnobHoldSource() = default;
};

struct LaneKnob {
	DirectControlHost* host = nullptr;
	const DirectControl* control = nullptr;
	const char* short_label = nullptr;		// shown in the page layout (up to 4 characters)

	// Freezing the lane holds this knob's edits. False for settings that live outside the lane (e.g. the	
	// global shuffle amounts), which keep working while the lane is frozen.
	bool frozen_with_lane = true;
	const LaneKnobHoldSource* hold_source = nullptr;	// optional: the knob's own reason for being held

	// Optional colour for the knob's flash, e.g. the colour of the pattern it edits; otherwise the lane's.
	bool has_colour = false;
	uint16_t colour = 0;
	
	//// Settings for knob behaviour/style
	bool centred = false;					// "normal" is the middle of the range: the ring lights from the centre
	// Values that are easy to hit exactly, e.g. "x1" or "no shuffle" (see session/knob_mapping.h).
	double detents[KnobMapping::max_detents] = {};
	uint8_t detent_count = 0;

	LaneKnob() = default;
	LaneKnob(DirectControlHost* host, const DirectControl* control, const char* short_label = nullptr, bool centred = false)
		: host(host), control(control), short_label(short_label), centred(centred) {}

	bool valid() const { return host != nullptr && control != nullptr; }

	LaneKnob& set_colour(uint16_t knob_colour) {
		has_colour = true;
		colour = knob_colour;
		return *this;
	}

	// value is in the control's own units; extra detents are ignored
	LaneKnob& add_detent(double value) {
		if (detent_count < KnobMapping::max_detents)
			detents[detent_count++] = value;
		return *this;
	}

	KnobMapping mapping() const {
		if (!valid()) return KnobMapping(0.0, 0.0, 0.0);

		return KnobMapping(
			control->minimum(*host),
			control->maximum(*host),
			control->step(*host),
			detents,
			detent_count
		);
	}

	const char* label() const {
		if (short_label != nullptr) return short_label;
		if (control != nullptr) 	return control->label;
		return "";
	}
};

struct LaneKnobPage {
	static constexpr uint8_t knob_count = 8;
	static constexpr uint8_t max_pages = 8;		// one per APC40 device bank button
	static constexpr uint8_t knobs_per_row = 4;

	const char* name = "";
	LaneKnob knobs[knob_count];
};

// Lays the knob labels out like the knobs themselves: two rows of four, in columns.
// Labels are cut to 4 characters so a row (19 characters) fits a 240-pixel screen in large text.
// e.g. "Den1 Den2 Den3 Den4\nMast Mut  Shf0 Shf1"
inline void lane_knob_page_layout(const LaneKnobPage& page, char* buffer, size_t capacity) {
	if (buffer == nullptr || capacity == 0) return;
	
	static constexpr int column_width = 5;
	static constexpr int label_width = column_width - 1;

	buffer[0] = '\0';
	
	size_t used = 0;
	for (uint8_t knob = 0; knob < LaneKnobPage::knob_count; ++knob) {
		if (knob == LaneKnobPage::knobs_per_row && used + 1 < capacity) {
			buffer[used++] = '\n';
			buffer[used] = '\0';
		}

		const char* label = "-";
		if (page.knobs[knob].valid())
			label = page.knobs[knob].label();

		// a space between columns, none after the last, so rows centre evenly
		const char* format = "%-*.*s ";
		if ((knob + 1) % LaneKnobPage::knobs_per_row == 0)
			format = "%-*.*s";
		const int written = snprintf(buffer + used, capacity - used, format, label_width, label_width, label);
		if (written < 0 || static_cast<size_t>(written) >= capacity - used)
			return;

		used += static_cast<size_t>(written);
	}
}
