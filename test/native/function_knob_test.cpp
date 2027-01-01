// Host test for include/session/function_knob.h (no firmware needed):
//   g++ -std=c++11 -Wall -Wextra -I include -I ../my_libraries/foundling/include test/native/function_knob_test.cpp -o function_knob_test && ./function_knob_test

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "session/function_knob.h"
#include "session/lane_knobs.h"

static bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

struct FakePattern {
	unsigned shuffle_group = 0;
};

static FunctionKnob make_group_knob(FakePattern& pattern) {
	return FunctionKnob(
		"Shuffle group",
		"TM 1",
		[](void* context) -> double {
			return static_cast<FakePattern*>(context)->shuffle_group;
		},
		[](void* context, double value) {
			static_cast<FakePattern*>(context)->shuffle_group = static_cast<unsigned>(value + 0.5);
		},
		&pattern,
		0,
		1
	);
}

// reads and writes through the functions, and keeps the value in range
static void sets_and_clamps() {
	FakePattern pattern;
	FunctionKnob knob = make_group_knob(pattern);
	assert(near(knob.get(knob), 0.0));
	assert(knob.set(knob, 1.0));
	assert(pattern.shuffle_group == 1);
	assert(near(knob.get(knob), 1.0));
	knob.set(knob, 7.0);
	assert(pattern.shuffle_group == 1);
	knob.set(knob, -3.0);
	assert(pattern.shuffle_group == 0);
}

// on a lane page, a two-value knob only ever gives those two values, and each maps back to itself
static void two_values_on_the_ring() {
	FakePattern pattern;
	FunctionKnob knob = make_group_knob(pattern);
	LaneKnob lane_knob(&knob, &knob, "Shuf#");
	const KnobMapping mapping = lane_knob.mapping();
	for (int position = 0; position <= KnobMapping::top; ++position) {
		const double value = mapping.value_for_knob(static_cast<uint8_t>(position));
		assert(near(value, 0.0) || near(value, 1.0));
	}
	assert(near(mapping.value_for_knob(mapping.knob_for_value(0.0)), 0.0));
	assert(near(mapping.value_for_knob(mapping.knob_for_value(1.0)), 1.0));
}

static void host_label_and_format() {
	FakePattern pattern;
	FunctionKnob knob = make_group_knob(pattern);
	assert(knob.get_direct_control_count() == 1);
	assert(knob.get_direct_control(0) == &knob);
	assert(knob.get_direct_control(1) == nullptr);
	assert(std::strcmp(knob.get_direct_control_host_label(), "TM 1") == 0);

	char buffer[16];
	knob.format_value(knob, 1.0, buffer, sizeof(buffer));
	assert(std::strcmp(buffer, "1") == 0);
	knob.formatter = [](double value, char* text, size_t capacity) {
		snprintf(text, capacity, "Group %.0f", value);
	};
	knob.format_value(knob, 1.0, buffer, sizeof(buffer));
	assert(std::strcmp(buffer, "Group 1") == 0);
}

int main() {
	sets_and_clamps();
	two_values_on_the_ring();
	host_label_and_format();
	printf("function_knob_test: all passed\n");
	return 0;
}
