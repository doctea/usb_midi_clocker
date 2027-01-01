// Host test for include/session/clip_lane.h (no firmware needed):
//   g++ -std=c++11 -Wall -Wextra -I include test/native/clip_lane_test.cpp -o clip_lane_test && ./clip_lane_test

#include <cassert>
#include <cstdio>
#include "session/clip_lane.h"

using Press = ClipLane::PressResult;
using Bar = ClipLane::BarResult;

// a quick press and release of a stored pad
static void tap(ClipLane &lane, int8_t row) {
	assert(lane.press(row, true, false) == Press::nothing);
	lane.released(row, false);
}

// a long press of a stored pad
static void hold(ClipLane &lane, int8_t row) {
	assert(lane.press(row, true, false) == Press::nothing);
	lane.held(row);
	lane.released(row, true);
}

int main() {
	// empty pad: store; shift: store (replace), even on a stored pad
	ClipLane lane;
	assert(lane.press(0, false, false) == Press::store);
	assert(lane.press(0, true, true) == Press::store);
	assert(!lane.waiting());

	// stored pad: queued on press, launched at the bar, keeping home first
	assert(lane.press(0, true, false) == Press::nothing);
	assert(lane.state(0, true) == ClipPadState::queued);
	lane.released(0, false);
	assert(lane.state(0, true) == ClipPadState::queued);
	assert(lane.bar(false) == Bar::launch_from_home);
	assert(lane.launched_row() == 0);
	assert(lane.state(0, true) == ClipPadState::playing);
	assert(lane.bar(false) == Bar::nothing);

	// another pad in the lane: switch at the bar, no new home
	tap(lane, 2);
	assert(lane.state(0, true) == ClipPadState::playing);
	assert(lane.state(2, true) == ClipPadState::queued);
	assert(lane.bar(false) == Bar::launch);
	assert(lane.launched_row() == 2);
	assert(lane.state(0, true) == ClipPadState::stored);

	// tapping the queued pad again: not launched after all (on release)
	tap(lane, 1);
	assert(lane.press(1, true, false) == Press::nothing);
	assert(lane.state(1, true) == ClipPadState::queued);
	lane.released(1, false);
	assert(lane.state(1, true) == ClipPadState::stored);
	assert(lane.bar(false) == Bar::nothing);
	assert(lane.launched_row() == 2);

	// the playing pad again: relaunched (undoes tweaks)
	tap(lane, 2);
	assert(lane.bar(false) == Bar::launch);

	// holding a pad: waits for the phrase, not just the bar
	hold(lane, 3);
	assert(lane.state(3, true) == ClipPadState::queued_phrase);
	assert(lane.bar(false) == Bar::nothing);
	assert(lane.launched_row() == 2);
	assert(lane.bar(true) == Bar::launch);
	assert(lane.launched_row() == 3);

	// holding the queued pad: also waits for the phrase, rather than cancelling
	tap(lane, 1);
	hold(lane, 1);
	assert(lane.state(1, true) == ClipPadState::queued_phrase);
	// ...and a tap on it then cancels
	tap(lane, 1);
	assert(lane.state(1, true) == ClipPadState::stored);

	// a hold or release for a pad that isn't the one pressed last does nothing
	assert(lane.press(4, true, false) == Press::nothing);
	lane.held(1);
	lane.released(1, true);
	assert(lane.state(4, true) == ClipPadState::queued);
	lane.released(4, false);
	assert(lane.bar(false) == Bar::launch);

	// Clip Stop: home at the bar; then nothing is playing
	lane.stop();
	assert(lane.stop_queued());
	assert(lane.bar(false) == Bar::go_home);
	assert(lane.launched_row() == ClipLane::none);
	assert(lane.bar(false) == Bar::nothing);

	// Clip Stop with nothing playing: drops a queued launch, nothing else
	tap(lane, 3);
	lane.stop();
	assert(!lane.waiting());
	assert(lane.bar(false) == Bar::nothing);

	// a launch queued after Clip Stop wins: the clip launches instead of going home
	tap(lane, 1);
	lane.bar(false);
	lane.stop();
	tap(lane, 4);
	assert(!lane.stop_queued());
	assert(lane.bar(false) == Bar::launch);
	assert(lane.launched_row() == 4);

	// let go: nothing playing, queued or going home; the next launch keeps a new home
	tap(lane, 2);
	lane.let_go();
	assert(!lane.waiting());
	assert(lane.launched_row() == ClipLane::none);
	assert(lane.state(4, true) == ClipPadState::stored);
	tap(lane, 4);
	assert(lane.bar(false) == Bar::launch_from_home);

	// deleting the playing clip: no longer shown as playing; Clip Stop then has nothing to do
	lane.cleared(4);
	assert(lane.launched_row() == ClipLane::none);
	assert(lane.state(4, false) == ClipPadState::empty);

	// Scene Launch: waits for the scene's bar, not just any bar or phrase; blinks like "at the phrase"
	ClipLane scene_lane;
	scene_lane.queue_with_scene(5);
	assert(scene_lane.waiting_for_scene());
	assert(scene_lane.state(5, true) == ClipPadState::queued_phrase);
	assert(scene_lane.bar(false) == Bar::nothing);
	assert(scene_lane.bar(true) == Bar::nothing);
	assert(scene_lane.bar(true, true) == Bar::launch_from_home);
	assert(scene_lane.launched_row() == 5);
	assert(!scene_lane.waiting_for_scene());

	// a pad pressed after Scene Launch wins: it's a normal launch at the bar, which the scene can't cancel
	scene_lane.queue_with_scene(6);
	tap(scene_lane, 7);
	assert(!scene_lane.waiting_for_scene());
	scene_lane.cancel_scene();
	assert(scene_lane.state(7, true) == ClipPadState::queued);
	assert(scene_lane.bar(false) == Bar::launch);

	// the scene cancelled: the launch waiting for it goes, the playing clip stays
	scene_lane.queue_with_scene(5);
	scene_lane.cancel_scene();
	assert(!scene_lane.waiting());
	assert(scene_lane.launched_row() == 7);

	// a row the lane already sounds like (the starting state after a project loads): playing at once,
	// with nothing queued; another pad launches as a switch (home is kept), Clip Stop goes home
	{
		ClipLane loaded;
		loaded.playing_already(0);
		assert(loaded.launched_row() == 0);
		assert(loaded.state(0, true) == ClipPadState::playing);
		assert(!loaded.waiting());
		tap(loaded, 1);
		assert(loaded.bar(false) == Bar::launch);
		assert(loaded.launched_row() == 1);
		loaded.stop();
		assert(loaded.bar(false) == Bar::go_home);
		assert(loaded.launched_row() == ClipLane::none);
	}

	printf("clip lane tests passed\n");
	return 0;
}
