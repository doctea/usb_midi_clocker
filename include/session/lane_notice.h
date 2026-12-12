#pragma once

// Something to tell the player about a lane, posted where it happens (often a controller callback,
// where drawing isn't allowed) and shown later from the main loop. Only the latest is kept: a newer
// message would replace an older one on screen anyway.
//
//   notice.post(lane, what);                    // e.g. in a button handler
//   if (notice.take(lane, what)) flash_lane(...);   // in loop()

#include <stdint.h>

class LaneNotice {
public:
	void post(uint8_t lane, uint8_t what = 0) {
		this->what = what;
		this->lane = lane;
	}

	bool take(uint8_t& lane, uint8_t& what) {
		if (this->lane == none)
			return false;
		lane = this->lane;
		what = this->what;
		this->lane = none;
		return true;
	}

	bool take(uint8_t& lane) {
		uint8_t what;
		return take(lane, what);
	}

private:
	static constexpr uint8_t none = 255;
	volatile uint8_t lane = none;
	volatile uint8_t what = 0;
};
