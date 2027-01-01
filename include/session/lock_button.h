#pragma once

// What a lane's lock button (APC40 Record Arm) does, with long presses. A press acts at once wherever
// that can't be wrong; keeping it held then upgrades to freeze:
//
//   Lane was   Press               Held                 Released before then
//   Off        lock                freeze               (stays locked)
//   Locked     -                   freeze               unlock
//   Frozen     unfreeze            -                    -
//
// A locked lane waits, because unlocking at once and then freezing would drop the seed lock for a
// moment, and a phrase starting in that gap would change the variation being kept.
// Shift + press, and lanes that can only freeze (Turing), freeze or unfreeze at once.
//
// One per lane. It doesn't touch the lane: each call says whether to change the lock, and to what.

#include "session/lane_lock_state.h"

class LockButton {
public:
	// Returns true, with the lock to set in `result`, when the lane's lock should change now.
	bool pressed(LaneLock current, bool shifted, bool lock_without_freeze, LaneLock& result) {
		waiting = Waiting::Nothing;
		if (
			shifted
			|| !lock_without_freeze
		) {
			result = LaneLock::Frozen;
			if (current == LaneLock::Frozen)
				result = LaneLock::Unlocked;
			return true;
		}
		if (current == LaneLock::Locked) {
			waiting = Waiting::FreezeOrUnlock;
			return false;
		}
		if (current == LaneLock::Frozen) {
			result = LaneLock::Unlocked;
			return true;
		}
		result = LaneLock::Locked;
		waiting = Waiting::Freeze;
		return true;
	}

	bool held(LaneLock& result) {
		if (waiting == Waiting::Nothing)
			return false;
		waiting = Waiting::Nothing;
		result = LaneLock::Frozen;
		return true;
	}

	bool released(bool was_held, LaneLock& result) {
		const bool unlock = waiting == Waiting::FreezeOrUnlock && !was_held;
		waiting = Waiting::Nothing;
		if (!unlock)
			return false;
		result = LaneLock::Unlocked;
		return true;
	}

private:
	enum class Waiting : uint8_t {
		Nothing,
		Freeze,				// locked on press; held upgrades to freeze
		FreezeOrUnlock		// was locked; held freezes, a short press unlocks on release
	};
	Waiting waiting = Waiting::Nothing;
};
