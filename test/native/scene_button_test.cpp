// Host test for include/session/scene_button.h (no firmware needed):
//   g++ -std=c++11 -Wall -Wextra -I include test/native/scene_button_test.cpp -o scene_button_test && ./scene_button_test

#include <cassert>
#include <cstdio>
#include "session/scene_button.h"

// What the scene ends up as after a gesture: 0 = not queued, 1 = next phrase, 2 = 2-phrase cycle.
static int apply(int scene, SceneAction action) {
	switch (action) {
		case SceneAction::queue_next_phrase:
			return 1;
		case SceneAction::queue_two_phrases:
			return 2;
		case SceneAction::cancel:
			return 0;
		case SceneAction::none:
			break;
	}
	return scene;
}

static int play(int scene, bool hold) {
	SceneButton button;
	scene = apply(scene, button.pressed(scene != 0));
	if (hold)
		scene = apply(scene, button.held());
	return apply(scene, button.released(hold));
}

int main() {
	// not queued: queued at once; holding waits for the 2-phrase cycle
	SceneButton button;
	assert(button.pressed(false) == SceneAction::queue_next_phrase);
	assert(play(0, false) == 1);
	assert(play(0, true) == 2);

	// queued: nothing on press; a tap cancels on release, holding waits for the 2-phrase cycle
	SceneButton queued;
	assert(queued.pressed(true) == SceneAction::none);
	assert(play(1, false) == 0);
	assert(play(1, true) == 2);
	assert(play(2, false) == 0);
	assert(play(2, true) == 2);

	// a release or hold without a press does nothing
	SceneButton idle;
	assert(idle.held() == SceneAction::none);
	assert(idle.released(true) == SceneAction::none);

	printf("scene button tests passed\n");
	return 0;
}
