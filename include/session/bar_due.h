#pragma once

// "Has a bar come round?", for things that wait for the bar (clip launches, mute/solo with Shift).
// due() is true once per bar: during the last tick before it, so changes are in place for the bar's
// first tick, or, if the main loop was too busy to see that tick, as soon as it can after. While the
// clock is stopped, at once. on_phrase says whether that bar also starts a phrase.
// Each user keeps its own, and calls due() from the main loop.

#include <stdint.h>
#include "bpm.h"

class BarDue {
public:
	bool due(bool &on_phrase) {
		on_phrase = true;
		if (!playing)
			return true;
		const uint32_t now = ticks;
		const uint32_t bar = BPM_PHASE_TICKS(now) / TICKS_PER_BAR;
		const uint32_t previous_bar = last_bar;
		last_bar = bar;

		if (is_bpm_on_bar(now + 1)) {
			if (handled_bar == bar)
				return false;
			handled_bar = bar;
			on_phrase = (bar + 1) % BARS_PER_PHRASE == 0;
			return true;
		}
		if (
			bar != previous_bar
			&& handled_bar != previous_bar
		) {
			// missed the end of the last bar: late, but still near its start
			handled_bar = previous_bar;
			on_phrase = bar % BARS_PER_PHRASE == 0;
			return true;
		}
		return false;
	}

private:
	uint32_t handled_bar = UINT32_MAX;	// the bar whose end has been handled
	uint32_t last_bar = 0;
};
