#pragma once

// What a launch button does, with long presses: Scene Launch buttons and clip pads both use it, so
// they feel the same. A press acts at once wherever that can't be wrong; keeping it held then
// waits longer ("later"):
//
//   Was         Press      Held           Released before then
//   not queued  launch     launch later   (stays queued)
//   queued      -          launch later   cancel
//
// What "later" means is up to the caller: for scenes the end of the 2-phrase cycle instead of the
// next phrase, for clip pads the next phrase instead of the next bar.
// A queued button waits for release, so that holding it doesn't cancel it first.
// One per button. It doesn't launch anything: each call says what to do.

#include <stdint.h>

enum class LaunchAction : uint8_t {
	none,
	launch,
	launch_later,
	cancel
};

class LaunchButton {
public:
	LaunchAction pressed(bool already_queued) {
		if (already_queued) {
			waiting = Waiting::later_or_cancel;
			return LaunchAction::none;
		}
		waiting = Waiting::later;
		return LaunchAction::launch;
	}

	LaunchAction held() {
		if (waiting == Waiting::nothing)
			return LaunchAction::none;
		waiting = Waiting::nothing;
		return LaunchAction::launch_later;
	}

	LaunchAction released(bool was_held) {
		const bool cancel = waiting == Waiting::later_or_cancel && !was_held;
		waiting = Waiting::nothing;
		if (!cancel)
			return LaunchAction::none;
		return LaunchAction::cancel;
	}

private:
	enum class Waiting : uint8_t {
		nothing,
		later,				// launched on press; held waits longer instead
		later_or_cancel		// was queued; held waits longer, a tap cancels
	};
	Waiting waiting = Waiting::nothing;
};
