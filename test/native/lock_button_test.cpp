// Host test for include/session/lock_button.h (no firmware needed):
//   g++ -std=c++11 -Wall -Wextra -I include test/native/lock_button_test.cpp -o lock_button_test && ./lock_button_test

#include <cassert>
#include <cstdio>
#include "session/lock_button.h"

// Plays a gesture on a lane that starts in `start`, applying each change, and returns where it ends up.
// `hold` = the long-press time passes before release; `lock_without_freeze` = false for Turing-like lanes.
static LaneLock play(LaneLock start, bool shifted, bool hold, bool lock_without_freeze = true) {
	LockButton button;
	LaneLock lane = start;
	LaneLock result = LaneLock::Unlocked;
	if (button.pressed(lane, shifted, lock_without_freeze, result))
		lane = result;
	if (hold && button.held(result))
		lane = result;
	if (button.released(hold, result))
		lane = result;
	return lane;
}

// What the lane shows at each moment, for checking that a press acts straight away.
static LaneLock after_press(LaneLock start) {
	LockButton button;
	LaneLock result = start;
	if (!button.pressed(start, false, true, result))
		return start;
	return result;
}

int main() {
	// Off: lock at once; holding upgrades to freeze
	assert(after_press(LaneLock::Unlocked) == LaneLock::Locked);
	assert(play(LaneLock::Unlocked, false, false) == LaneLock::Locked);
	assert(play(LaneLock::Unlocked, false, true) == LaneLock::Frozen);

	// Locked: nothing on press (the seed lock is kept); tap unlocks on release, hold freezes
	assert(after_press(LaneLock::Locked) == LaneLock::Locked);
	assert(play(LaneLock::Locked, false, false) == LaneLock::Unlocked);
	assert(play(LaneLock::Locked, false, true) == LaneLock::Frozen);

	// Frozen: unfreeze at once; holding does nothing more
	assert(after_press(LaneLock::Frozen) == LaneLock::Unlocked);
	assert(play(LaneLock::Frozen, false, false) == LaneLock::Unlocked);
	assert(play(LaneLock::Frozen, false, true) == LaneLock::Unlocked);

	// Shift: freeze, or unfreeze, at once, held or not
	assert(play(LaneLock::Unlocked, true, false) == LaneLock::Frozen);
	assert(play(LaneLock::Locked, true, false) == LaneLock::Frozen);
	assert(play(LaneLock::Frozen, true, false) == LaneLock::Unlocked);
	assert(play(LaneLock::Unlocked, true, true) == LaneLock::Frozen);

	// Lanes that can only freeze (Turing)
	assert(play(LaneLock::Unlocked, false, false, false) == LaneLock::Frozen);
	assert(play(LaneLock::Frozen, false, true, false) == LaneLock::Unlocked);

	// A release or hold without a press changes nothing; a second release changes nothing
	{
		LockButton button;
		LaneLock result = LaneLock::Unlocked;
		assert(!button.held(result));
		assert(!button.released(false, result));
		assert(!button.pressed(LaneLock::Locked, false, true, result));
		assert(button.released(false, result) && result == LaneLock::Unlocked);
		assert(!button.released(false, result));
	}

	printf("lock button tests passed\n");
	return 0;
}
