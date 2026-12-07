#pragma once

// Lets Parameters sit on lane knob pages: the knob edits the Parameter's base value (modulation still
// applies on top), through the same DirectControl interface as plain settings.

#include "Config.h"

#ifdef ENABLE_PARAMETERS

#include <stdio.h>
#include <string.h>
#include "direct_controls.h"
#include "parameter_list.h"
#include "parameters/Parameter.h"
#include "session/lane_knobs.h"
#ifdef ENABLE_SHUFFLE
	#include "sequencer/shuffle.h"
#endif

// The Parameter with this exact label, or nullptr. For finding the Parameters a knob page wants.
inline FloatParameter* find_parameter(ParameterList* list, const char* label) {
	if (list == nullptr || label == nullptr)
		return nullptr;
	for (auto* parameter : *list) {
		if (strcmp(parameter->label, label) == 0)
			return parameter;
	}
	return nullptr;
}

// One knob step per whole number, for a Parameter holding a whole number (or a bool) in a small range.
// A finer step leaves the knob ring between values, so it gets pushed back.
inline double whole_number_step(FloatParameter* parameter) {
	if (parameter == nullptr)
		return 0.01;
	const float range = parameter->getMaximumDataLimit() - parameter->getMinimumDataLimit();
	if (range < 1.0f)
		return 0.01;
	return 1.0 / range;
}

// One Parameter, as a knob. Its own host, so feedback reads "<owner>: <label> <value>".
class ParameterKnob : public DirectControlHost, public DirectControl {
public:
	// Optional: show the value in other terms, e.g. a knob position as a multiplier.
	using formatter_function = void (*)(float normal, char* buffer, size_t capacity);

	FloatParameter* parameter;
	const char* owner_label;
	formatter_function formatter = nullptr;
	// Fraction of the range per knob step. Match the Parameter's real resolution (e.g. 1/8 for a
	// 0-8 whole-number value), or the knob ring gets pushed back between values.
	double value_step = 0.01;

	ParameterKnob(FloatParameter* parameter, const char* label, const char* owner_label, double value_step = 0.01)
		: DirectControl("value", label), parameter(parameter), owner_label(owner_label), value_step(value_step) {}

	size_t get_direct_control_count() const override { return 1; }
	const DirectControl* get_direct_control(size_t index) const override {
		if (index == 0)
			return this;
		return nullptr;
	}
	const char* get_direct_control_host_label() override { return owner_label; }

	double get(const DirectControlHost&) const override { return parameter->getCurrentNormalValue(); }
	bool set(DirectControlHost&, double value) const override {
		parameter->updateValueFromNormal(static_cast<float>(value));
		return true;
	}
	double minimum(const DirectControlHost&) const override { return 0.0; }
	double maximum(const DirectControlHost&) const override { return 1.0; }
	double step(const DirectControlHost&) const override { return value_step; }

	void format_value(const DirectControlHost&, double, char* buffer, size_t capacity) const override {
		if (buffer == nullptr || capacity == 0)
			return;
		if (formatter != nullptr) {
			formatter(parameter->getCurrentNormalValue(), buffer, capacity);
			return;
		}
		snprintf(buffer, capacity, "%s", parameter->getFormattedValue());
	}
};

// A Parameter shown and set as its effective value after a scale factor, e.g. a density group times the
// master density. Showing the scaled value makes the knob's ring move when the factor changes; turning
// the knob sets the effective value, by storing shown / factor. Scaled values past the top of the range
// show as full. With a factor of 0 there is nothing to hear, so the knob shows and sets the stored value
// instead (e.g. set the groups up silently with master down, then bring master in), and reports itself
// as held so the controller can show that.
class ScaledParameterKnob : public ParameterKnob, public LaneKnobHoldSource {
public:
	using factor_function = float (*)(void* context);
	static constexpr float minimum_factor = 0.001f;

	factor_function factor;
	void* context;

	ScaledParameterKnob(
		FloatParameter* parameter,
		const char* label,
		const char* owner_label,
		factor_function factor,
		void* context
	) : ParameterKnob(parameter, label, owner_label), factor(factor), context(context) {}

	float current_factor() const {
		if (factor == nullptr)
			return 1.0f;
		return factor(context);
	}

	double get(const DirectControlHost&) const override {
		const float scale = current_factor();
		if (scale < minimum_factor)
			return parameter->getCurrentNormalValue();
		const double effective = parameter->getCurrentNormalValue() * scale;
		if (effective > 1.0)
			return 1.0;
		return effective;
	}

	bool set(DirectControlHost& host, double value) const override {
		const float scale = current_factor();
		if (scale < minimum_factor)
			return ParameterKnob::set(host, value);
		double stored = value / scale;
		if (stored > 1.0)
			stored = 1.0;
		else if (stored < 0.0)
			stored = 0.0;
		return ParameterKnob::set(host, stored);
	}

	const char* knob_held_reason() const override {
		if (current_factor() < minimum_factor)
			return "master x0";
		return nullptr;
	}

	// e.g. "0.45 (set 0.60)": the effective value, then what is stored; just the stored value at x0
	void format_value(const DirectControlHost&, double, char* buffer, size_t capacity) const override {
		if (buffer == nullptr || capacity == 0)
			return;
		if (current_factor() < minimum_factor) {
			snprintf(buffer, capacity, "%s", parameter->getFormattedValue());
			return;
		}
		const float stored = parameter->getCurrentNormalValue();
		char effective_text[16];
		snprintf(effective_text, sizeof(effective_text), "%s", parameter->getFormattedValue(stored * current_factor()));
		snprintf(buffer, capacity, "%s (set %s)", effective_text, parameter->getFormattedValue());
	}
};

#ifdef ENABLE_SHUFFLE
	// The knob for a shuffle group's amount, or nullptr if it has no Parameter.
	inline ParameterKnob* make_shuffle_amount_knob(uint8_t group, const char* owner_label) {
		static const char* const labels[] = {"Shuffle 0", "Shuffle 1"};
		if (group >= sizeof(labels) / sizeof(labels[0]))
			return nullptr;
		char parameter_label[24];
		snprintf(parameter_label, sizeof(parameter_label), "Shuffle amount %u", static_cast<unsigned>(group));
		FloatParameter* amount = find_parameter(shuffle_pattern_wrapper.getParameters(), parameter_label);
		if (amount == nullptr)
			return nullptr;
		return new ParameterKnob(amount, labels[group], owner_label);
	}

	// -1..1 with no shuffle in the middle. Shuffle is shared by the whole system, so freezing a lane
	// doesn't hold it.
	inline LaneKnob shuffle_amount_lane_knob(ParameterKnob* knob, const char* short_label) {
		if (knob == nullptr)
			return LaneKnob();
		LaneKnob lane_knob(knob, knob, short_label, true);
		lane_knob.add_detent(0.5);
		lane_knob.frozen_with_lane = false;
		return lane_knob;
	}
#endif

#endif
