// Host test for include/session/launch_button.h (no firmware needed):
//   g++ -std=c++11 -Wall -Wextra -I include test/native/launch_button_test.cpp -o launch_button_test && ./launch_button_test

#include <cassert>
#include <cstdio>
#include "session/launch_button.h"

// What the button's target ends up as after a gesture: 0 = not queued, 1 = queued, 2 = queued for later.
static int apply(int target, LaunchAction action) {
	switch (action) {
		case LaunchAction::launch:
			return 1;
		case LaunchAction::launch_later:
			return 2;
		case LaunchAction::cancel:
			return 0;
		case LaunchAction::none:
			break;
	}
	return target;
}

static int play(int target, bool hold) {
	LaunchButton button;
	target = apply(target, button.pressed(target != 0));
	if (hold)
		target = apply(target, button.held());
	return apply(target, button.released(hold));
}

int main() {
	// not queued: queued at once; holding waits longer
	LaunchButton button;
	assert(button.pressed(false) == LaunchAction::launch);
	assert(play(0, false) == 1);
	assert(play(0, true) == 2);

	// queued: nothing on press; a tap cancels on release, holding waits longer
	LaunchButton queued;
	assert(queued.pressed(true) == LaunchAction::none);
	assert(play(1, false) == 0);
	assert(play(1, true) == 2);
	assert(play(2, false) == 0);
	assert(play(2, true) == 2);

	// a release or hold without a press does nothing
	LaunchButton idle;
	assert(idle.held() == LaunchAction::none);
	assert(idle.released(true) == LaunchAction::none);

	printf("launch button tests passed\n");
	return 0;
}
