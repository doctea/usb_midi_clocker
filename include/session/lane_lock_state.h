#pragma once

#include <stdint.h>

// Session lane states that behaviours know about (behaviour_base.h includes this).

// Lane lock.
// Locked: keeps the current variation (no new mutation); modulation and knob edits still work.
// Frozen: nothing changes. No mutation and no modulation; knob edits are kept for when it unfreezes.
enum class LaneLock : uint8_t {
	Unlocked,
	Frozen,
	Locked
};

// The name shown in messages and the console, e.g. "frozen".
inline const char* lane_lock_name(LaneLock lock) {
	switch (lock) {
		case LaneLock::Locked:
			return "locked";
		case LaneLock::Frozen:
			return "frozen";
		case LaneLock::Unlocked:
			break;
	}
	return "unlocked";
}

// Whether a behaviour can go on a Session lane, and what mute means for it: a generator's outgoing
// connections are silenced, a destination's incoming ones. A behaviour says which it is by overriding
// DeviceBehaviourUltimateBase::get_lane_role(); that is all it takes to appear in the lane list.
enum class LaneRole : uint8_t {
	None,
	Generator,
	Destination
};
