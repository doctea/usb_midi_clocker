// Host test for include/session/knob_mapping.h (no firmware needed):
//   g++ -std=c++11 -Wall -Wextra -I include test/native/knob_mapping_test.cpp -o knob_mapping_test && ./knob_mapping_test

#include <cassert>
#include <cmath>
#include <cstdio>
#include <set>
#include "session/knob_mapping.h"

static bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

// Every knob position's value, put back on the ring, lands on the same key, so the ring is never pushed
// around while turning; and the ring position for any key maps back to that key.
static void check_round_trips(const KnobMapping& mapping) {
	for (int knob = 0; knob <= KnobMapping::top; ++knob) {
		const long key = mapping.key_for_knob(static_cast<uint8_t>(knob));
		assert(mapping.key_for_value(mapping.value_for_key(key)) == key);
		assert(mapping.key_for_knob(mapping.knob_for_key(key)) == key);
	}
}

static void no_detents_matches_plain_steps() {
	const KnobMapping mapping(0.0, 1.0, 0.01);
	assert(mapping.detent_count == 0);
	assert(near(mapping.value_for_knob(0), 0.0));
	assert(near(mapping.value_for_knob(127), 1.0));
	assert(mapping.knob_for_value(0.5) == 64);		// round(0.5 * 127)
	check_round_trips(mapping);
}

static void centre_detent() {
	const double centre = 0.5;
	const KnobMapping mapping(0.0, 1.0, 0.01, &centre, 1);
	assert(mapping.detent_count == 1);

	// a run of knob positions in the middle all give exactly the centre
	int at_centre = 0;
	for (int knob = 0; knob <= KnobMapping::top; ++knob) {
		if (mapping.value_for_knob(static_cast<uint8_t>(knob)) == centre)
			++at_centre;
	}
	assert(at_centre >= 6);
	assert(mapping.value_for_knob(mapping.knob_for_value(centre)) == centre);

	// the ends are still reachable, and every other step can still be reached
	assert(near(mapping.value_for_knob(0), 0.0));
	assert(near(mapping.value_for_knob(127), 1.0));
	std::set<long> keys;
	for (int knob = 0; knob <= KnobMapping::top; ++knob)
		keys.insert(mapping.key_for_knob(static_cast<uint8_t>(knob)));
	assert(keys.size() == 101);		// steps 0..100, with step 50 reached as the detent

	// values only near the detent snap to it on the ring
	assert(mapping.knob_for_value(0.5) == mapping.knob_for_value(0.501));
	assert(mapping.knob_for_value(0.49) < mapping.knob_for_value(0.5));
	assert(mapping.knob_for_value(0.51) > mapping.knob_for_value(0.5));
	check_round_trips(mapping);
}

static void off_step_detent_is_exact() {
	// e.g. density "as written": 0.6666 of 1.5, which isn't on a 0.01 step
	const double as_written = 0.6666 / 1.5;
	const KnobMapping mapping(0.0, 1.0, 0.01, &as_written, 1);
	assert(mapping.value_for_knob(mapping.knob_for_value(as_written)) == as_written);
	// a value set elsewhere close to it (0.44) is shown at the detent
	assert(mapping.key_for_value(0.44) == mapping.key_for_value(as_written));
	check_round_trips(mapping);
}

static void two_detents_and_bipolar_range() {
	const double detents[2] = {0.5, -0.5};		// given out of order
	const KnobMapping mapping(-1.0, 1.0, 0.02, detents, 2);
	assert(mapping.detent_count == 2);
	assert(mapping.detents[0] < mapping.detents[1]);
	assert(mapping.knob_for_value(-0.5) < mapping.knob_for_value(0.0));
	assert(mapping.knob_for_value(0.0) < mapping.knob_for_value(0.5));
	check_round_trips(mapping);
}

static void ignored_detents() {
	const double edges[2] = {0.0, 1.0};
	assert(KnobMapping(0.0, 1.0, 0.01, edges, 2).detent_count == 0);
	// coarse controls (e.g. mutation amount, 0-8) don't get detents
	const double middle = 0.5;
	const KnobMapping coarse(0.0, 1.0, 1.0 / 8, &middle, 1);
	assert(coarse.detent_count == 0);
	check_round_trips(coarse);
}

int main() {
	no_detents_matches_plain_steps();
	centre_detent();
	off_step_detent_is_exact();
	two_detents_and_bipolar_range();
	ignored_detents();
	puts("knob mapping tests passed");
	return 0;
}
