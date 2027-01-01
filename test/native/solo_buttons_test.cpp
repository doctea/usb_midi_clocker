// Host test for include/session/solo_buttons.h (no firmware needed):
//   g++ -std=c++11 -Wall -Wextra -I include test/native/solo_buttons_test.cpp -o solo_buttons_test && ./solo_buttons_test

#include <cassert>
#include <cstdio>
#include "session/solo_buttons.h"

static constexpr uint8_t lane1 = 1 << 0;
static constexpr uint8_t lane2 = 1 << 1;
static constexpr uint8_t lane3 = 1 << 2;

// press and release one button, nothing else held
static uint8_t tap(SoloButtons& buttons, uint8_t lane, uint8_t soloed) {
	soloed = buttons.pressed(lane, soloed);
	return buttons.released(lane, soloed);
}

int main() {
	SoloButtons buttons;
	uint8_t soloed = 0;

	// a tap solos just that lane, at once
	soloed = buttons.pressed(0, soloed);
	assert(soloed == lane1);
	soloed = buttons.released(0, soloed);
	assert(soloed == lane1);
	assert(!buttons.any_held());

	// a tap on another lane moves the solo to it
	soloed = tap(buttons, 1, soloed);
	assert(soloed == lane2);

	// a tap on the soloed lane un-solos it, on release
	soloed = buttons.pressed(1, soloed);
	assert(soloed == lane2);
	soloed = buttons.released(1, soloed);
	assert(soloed == 0);

	// hold one, press others: they add at once, and nothing changes on release
	soloed = buttons.pressed(0, soloed);
	assert(soloed == lane1);
	assert(buttons.any_held());
	soloed = buttons.pressed(2, soloed);
	assert(soloed == (lane1 | lane3));
	soloed = buttons.released(2, soloed);
	soloed = buttons.released(0, soloed);
	assert(soloed == (lane1 | lane3));

	// hold a soloed lane to add another: the held one stays soloed on release
	soloed = buttons.pressed(0, soloed);
	soloed = buttons.pressed(1, soloed);
	assert(soloed == (lane1 | lane2 | lane3));
	soloed = buttons.released(0, soloed);
	soloed = buttons.released(1, soloed);
	assert(soloed == (lane1 | lane2 | lane3));

	// hold one, press a soloed lane: that one comes out at once
	soloed = buttons.pressed(0, soloed);
	soloed = buttons.pressed(2, soloed);
	assert(soloed == (lane1 | lane2));
	soloed = buttons.released(2, soloed);
	soloed = buttons.released(0, soloed);
	assert(soloed == (lane1 | lane2));

	// with several soloed, a tap on an unsoloed lane makes it the only one
	soloed = tap(buttons, 2, soloed);
	assert(soloed == lane3);

	// with several soloed, a tap on a soloed lane takes just that one out
	soloed = lane1 | lane2;
	soloed = tap(buttons, 0, soloed);
	assert(soloed == lane2);

	// a lane out of range changes nothing
	assert(buttons.pressed(8, lane2) == lane2);
	assert(buttons.released(8, lane2) == lane2);
	assert(!buttons.any_held());

	printf("solo_buttons_test: all passed\n");
	return 0;
}
