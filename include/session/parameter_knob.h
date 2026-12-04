#pragma once

// Lets Parameters sit on lane knob pages: the knob edits the Parameter's base value (modulation still
// applies on top), through the same DirectControl interface as plain settings.

#include "Config.h"

#ifdef ENABLE_PARAMETERS

#include <stdio.h>
#include "direct_controls.h"
#include "parameters/Parameter.h"

// One Parameter, as a knob. Its own host, so feedback reads "<owner>: <label> <value>".
class ParameterKnob : public DirectControlHost, public DirectControl {
public:
	FloatParameter* parameter;
	const char* owner_label;

	ParameterKnob(FloatParameter* parameter, const char* label, const char* owner_label)
		: DirectControl("value", label), parameter(parameter), owner_label(owner_label) {}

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
	double step(const DirectControlHost&) const override { return 0.01; }

	void format_value(const DirectControlHost&, double, char* buffer, size_t capacity) const override {
		if (buffer != nullptr && capacity > 0)
			snprintf(buffer, capacity, "%s", parameter->getFormattedValue());
	}
};

#endif
