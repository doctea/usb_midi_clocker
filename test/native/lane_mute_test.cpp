// Host test for include/session/lane_mute.h (no firmware needed):
//   g++ -std=c++11 -Wall -Wextra -I include test/native/lane_mute_test.cpp -o lane_mute_test && ./lane_mute_test

#include <cassert>
#include <cstdio>
#include "session/lane_mute.h"

// lane 1 = EucDrums (generator), lane 2 = FlexiArp (generator), lane 3 = Neutron (destination)
static constexpr uint8_t eucdrums = 1 << 0;
static constexpr uint8_t flexiarp = 1 << 1;
static constexpr uint8_t neutron = 1 << 2;
static constexpr uint8_t none = 0;

static bool silenced(const LaneMuteState& state, uint8_t from, uint8_t to, bool follows_solo = false) {
	return lane_connection_silenced(state, from, to, follows_solo);
}

int main() {
	LaneMuteState state;
	state.destinations = neutron;

	// nothing muted or soloed: everything plays
	assert(!silenced(state, eucdrums, neutron));
	assert(!silenced(state, none, none, true));

	// muting a generator silences its outgoing connections, not what comes in
	state.muted = flexiarp;
	assert(silenced(state, flexiarp, neutron));
	assert(silenced(state, flexiarp, none));
	assert(!silenced(state, none, flexiarp));		// keyboard -> FlexiArp still arrives
	assert(!silenced(state, eucdrums, neutron));

	// muting a destination silences its incoming connections, from lanes or not
	state.muted = neutron;
	assert(silenced(state, eucdrums, neutron));
	assert(silenced(state, none, neutron));
	assert(!silenced(state, eucdrums, none));

	// soloing a destination keeps what feeds it, and silences the other lanes
	state.muted = 0;
	state.soloed = neutron;
	assert(!silenced(state, eucdrums, neutron));
	assert(silenced(state, eucdrums, none));
	assert(silenced(state, flexiarp, none));
	assert(silenced(state, none, flexiarp));

	// soloing a generator keeps its connections, wherever they go
	state.soloed = eucdrums;
	assert(!silenced(state, eucdrums, neutron));
	assert(!silenced(state, eucdrums, none));
	assert(silenced(state, flexiarp, none));

	// two solos: both play
	state.soloed = eucdrums | flexiarp;
	assert(!silenced(state, flexiarp, none));
	assert(!silenced(state, eucdrums, none));

	// connections not on a lane: solo only silences them if they follow solo
	assert(!silenced(state, none, none));
	assert(silenced(state, none, none, true));

	// mute wins over solo: a soloed, muted generator is still silent
	state.soloed = eucdrums;
	state.muted = eucdrums;
	assert(silenced(state, eucdrums, none));

	printf("lane mute tests passed\n");
	return 0;
}
