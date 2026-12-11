#pragma once

// The Solo buttons' rules (docs/session-mute.md), as lanes in bits (bit 0 = lane 1):
// - press a lane that isn't soloed: it becomes the only soloed lane, at once;
// - press a soloed lane: it's un-soloed when released, so it can be held while adding others;
// - press while another Solo is held: adds or removes that lane at once, and nothing changes on release.
// Everything you'd hear happens on press, except un-soloing, which waits for the release.
//
// Each call is given the soloed lanes as they are (or will be), and returns them as they should be.
// No hardware or other code: tested by test/native/solo_buttons_test.cpp.

#include <stdint.h>

class SoloButtons {
public:
	uint8_t pressed(uint8_t lane, uint8_t soloed) {
		const uint8_t bit = lane_bit(lane);
		if (bit == 0)
			return soloed;
		if (held != 0) {
			// a combination: nothing held changes on release
			held |= bit;
			unsolo_on_release = 0;
			return soloed ^ bit;
		}
		held = bit;
		if ((soloed & bit) == 0)
			return bit;
		unsolo_on_release = bit;
		return soloed;
	}

	uint8_t released(uint8_t lane, uint8_t soloed) {
		const uint8_t bit = lane_bit(lane);
		held &= static_cast<uint8_t>(~bit);
		if ((unsolo_on_release & bit) == 0)
			return soloed;
		unsolo_on_release &= static_cast<uint8_t>(~bit);
		return soloed & static_cast<uint8_t>(~bit);
	}

	// True while any Solo button is held, i.e. a press now would add to the selection.
	bool any_held() const { return held != 0; }

	// E.g. when the controller is unplugged mid-press: no releases will come.
	void forget() {
		held = 0;
		unsolo_on_release = 0;
	}

private:
	uint8_t held = 0;
	uint8_t unsolo_on_release = 0;

	static uint8_t lane_bit(uint8_t lane) {
		if (lane >= 8)
			return 0;
		return static_cast<uint8_t>(1u << lane);
	}
};
