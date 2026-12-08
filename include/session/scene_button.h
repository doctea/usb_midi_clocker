#pragma once

// What a Scene Launch button does, with long presses. A press acts at once wherever that can't be
// wrong; keeping it held then waits longer, for the end of the current 2-phrase cycle:
//
//   Scene was   Press                Held                  Released before then
//   not queued  queue (next phrase)  queue (2-phrase)      (stays queued)
//   queued      -                    queue (2-phrase)      cancel
//
// A queued scene waits for release, so that holding it doesn't cancel it first.
// One per button. It doesn't touch the scene: each call says what to do.

#include <stdint.h>

enum class SceneAction : uint8_t {
	none,
	queue_next_phrase,
	queue_two_phrases,
	cancel
};

class SceneButton {
public:
	SceneAction pressed(bool already_queued) {
		if (already_queued) {
			waiting = Waiting::two_phrases_or_cancel;
			return SceneAction::none;
		}
		waiting = Waiting::two_phrases;
		return SceneAction::queue_next_phrase;
	}

	SceneAction held() {
		if (waiting == Waiting::nothing)
			return SceneAction::none;
		waiting = Waiting::nothing;
		return SceneAction::queue_two_phrases;
	}

	SceneAction released(bool was_held) {
		const bool cancel = waiting == Waiting::two_phrases_or_cancel && !was_held;
		waiting = Waiting::nothing;
		if (!cancel)
			return SceneAction::none;
		return SceneAction::cancel;
	}

private:
	enum class Waiting : uint8_t {
		nothing,
		two_phrases,				// queued on press; held waits for the 2-phrase cycle instead
		two_phrases_or_cancel		// was queued; held waits for the 2-phrase cycle, a tap cancels
	};
	Waiting waiting = Waiting::nothing;
};
