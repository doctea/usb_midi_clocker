#pragma once

// A knob for a setting that has no Parameter, e.g. a pattern's shuffle group: built from a getter, a
// setter and a range. Its own host, so feedback reads "<owner>: <label> <value>".

#include <stdio.h>
#include "direct_controls.h"

class FunctionKnob : public DirectControlHost, public DirectControl {
public:
	using getter_function = double (*)(void* context);
	using setter_function = void (*)(void* context, double value);
	// Optional: show the value in other terms, e.g. a group number as "Group 1".
	using formatter_function = void (*)(double value, char* buffer, size_t capacity);

	getter_function getter;
	setter_function setter;
	void* context;
	double minimum_value;
	double maximum_value;
	double value_step;
	const char* owner_label;
	formatter_function formatter = nullptr;

	FunctionKnob(
		const char* label,
		const char* owner_label,
		getter_function getter,
		setter_function setter,
		void* context,
		double minimum_value,
		double maximum_value,
		double value_step = 1.0
	) : DirectControl("value", label),
		getter(getter),
		setter(setter),
		context(context),
		minimum_value(minimum_value),
		maximum_value(maximum_value),
		value_step(value_step),
		owner_label(owner_label) {}

	size_t get_direct_control_count() const override { return 1; }
	const DirectControl* get_direct_control(size_t index) const override {
		if (index == 0)
			return this;
		return nullptr;
	}
	const char* get_direct_control_host_label() override { return owner_label; }

	double get(const DirectControlHost&) const override {
		if (getter == nullptr)
			return minimum_value;
		return getter(context);
	}
	bool set(DirectControlHost&, double value) const override {
		if (setter == nullptr)
			return false;
		if (value < minimum_value)
			value = minimum_value;
		else if (value > maximum_value)
			value = maximum_value;
		setter(context, value);
		return true;
	}
	double minimum(const DirectControlHost&) const override { return minimum_value; }
	double maximum(const DirectControlHost&) const override { return maximum_value; }
	double step(const DirectControlHost&) const override { return value_step; }

	void format_value(const DirectControlHost& host, double value, char* buffer, size_t capacity) const override {
		if (buffer == nullptr || capacity == 0)
			return;
		if (formatter != nullptr) {
			formatter(value, buffer, capacity);
			return;
		}
		DirectControl::format_value(host, value, buffer, capacity);
	}
};
