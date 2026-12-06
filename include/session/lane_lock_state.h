#pragma once

#include <stdint.h>

// Session lane lock states.
// Locked: keeps the current variation (no new mutation); modulation and knob edits still work.
// Frozen: nothing changes. No mutation and no modulation; knob edits are kept for when it unfreezes.
enum class LaneLock : uint8_t {
	Unlocked,
	Frozen,
	Locked
};
