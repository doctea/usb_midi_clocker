#pragma once

// What a lane's clip pads and Clip Stop button do. A clip is a stored copy of the lane's settings
// and its variation; launching one puts them back, at the next bar.
//
//   Press an empty pad          store the lane as it is now there (you hear no change)
//   Press a stored pad          launch it at the next bar (also the playing one: undoes tweaks)
//   Hold a stored pad           launch it at the next phrase instead
//   Tap the queued pad again    don't launch it after all
//   Shift + pad                 store the lane as it is now there, replacing what was stored
//   Clip Stop                   at the next bar, go home: back to how the lane was before the first launch
//   Shift + Clip Stop           let go: keep the sound, stop following clips, forget home
//
// The first launch from "no clip playing" keeps a copy of the lane first (home), so Clip Stop can
// go back to it. Press, hold and release follow session/launch_button.h, the same as Scene Launch.
// It doesn't touch any settings: it says what to store or apply, and SessionClips does it.

#include <stdint.h>
#include "session/launch_button.h"

enum class ClipPadState : uint8_t {
	empty,
	stored,
	queued,			// launches at the next bar
	queued_phrase,	// launches at the next phrase
	playing
};

class ClipLane {
public:
	static constexpr int8_t none = -1;

	// What a pad press needs doing now.
	enum class PressResult : uint8_t {
		nothing,	// queued, or waiting for the hold or release; the launch happens at the bar
		store		// store the lane's settings in that pad
	};

	// What to do at the bar.
	enum class BarResult : uint8_t {
		nothing,
		launch,				// apply the clip in launched_row()
		launch_from_home,	// keep the lane as it is now as home first, then launch
		go_home				// apply home
	};

	PressResult press(int8_t row, bool has_clip, bool shifted) {
		if (
			shifted
			|| !has_clip
		) {
			button_row = none;
			return PressResult::store;
		}
		button_row = row;
		act(button.pressed(row == queued_row), row);
		return PressResult::nothing;
	}

	// The pad pressed last has been held down long enough.
	void held(int8_t row) {
		if (row != button_row)
			return;
		act(button.held(), row);
	}

	void released(int8_t row, bool was_held) {
		if (row != button_row)
			return;
		act(button.released(was_held), row);
		button_row = none;
	}

	// Clip Stop: drops a queued launch, and goes home at the bar if a clip is playing.
	void stop() {
		queued_row = none;
		stop_is_queued = playing_row != none;
	}

	// Shift + Clip Stop: nothing is playing or queued any more, and the lane keeps its sound.
	void let_go() {
		playing_row = none;
		queued_row = none;
		stop_is_queued = false;
	}

	// Called at each bar; on_phrase when the bar also starts a phrase.
	BarResult bar(bool on_phrase) {
		if (queued_row != none) {
			if (
				queued_at_phrase
				&& !on_phrase
			)
				return BarResult::nothing;
			const bool from_home = playing_row == none;
			playing_row = queued_row;
			queued_row = none;
			if (from_home)
				return BarResult::launch_from_home;
			return BarResult::launch;
		}
		if (stop_is_queued) {
			stop_is_queued = false;
			playing_row = none;
			return BarResult::go_home;
		}
		return BarResult::nothing;
	}

	// A pad's clip was deleted: it can't be queued or playing any more. If it was playing, the lane
	// keeps its current settings and nothing counts as playing (so home isn't needed).
	void cleared(int8_t row) {
		if (queued_row == row)
			queued_row = none;
		if (playing_row == row)
			playing_row = none;
	}

	// Forget everything, e.g. when a different behaviour is put on the lane.
	void reset() {
		let_go();
		button_row = none;
	}

	ClipPadState state(int8_t row, bool has_clip) const {
		if (!has_clip)
			return ClipPadState::empty;
		if (row == queued_row) {
			if (queued_at_phrase)
				return ClipPadState::queued_phrase;
			return ClipPadState::queued;
		}
		if (row == playing_row)
			return ClipPadState::playing;
		return ClipPadState::stored;
	}

	int8_t launched_row() const { return playing_row; }
	int8_t queued() const { return queued_row; }
	bool stop_queued() const { return stop_is_queued; }
	// Something will happen at a bar.
	bool waiting() const {
		return queued_row != none
			|| stop_is_queued;
	}

private:
	int8_t playing_row = none;
	int8_t queued_row = none;
	bool queued_at_phrase = false;
	bool stop_is_queued = false;
	LaunchButton button;			// the pad pressed last
	int8_t button_row = none;

	void act(LaunchAction action, int8_t row) {
		switch (action) {
			case LaunchAction::launch:
				queue(row, false);
				return;
			case LaunchAction::launch_later:
				queue(row, true);
				return;
			case LaunchAction::cancel:
				if (queued_row == row)
					queued_row = none;
				return;
			case LaunchAction::none:
				return;
		}
	}

	void queue(int8_t row, bool at_phrase) {
		queued_row = row;
		queued_at_phrase = at_phrase;
		stop_is_queued = false;
	}
};
