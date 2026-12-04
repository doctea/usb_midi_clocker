#pragma once

// Lane-lock helpers shared by the sequencer-based behaviours (EucDrums, FlexiArp, Turing):
// locking a lane locks every pattern in its sequencer, using the patterns' existing lock.

#include "sequencer/Base/Sequencer.h"

// A lane counts as locked only when every one of its patterns is.
inline bool lane_lock_all_patterns_locked(BaseSequencer* sequencer) {
	if (sequencer == nullptr || sequencer->get_number_patterns() == 0)
		return false;
	for (uint8_t index = 0; index < sequencer->get_number_patterns(); ++index) {
		SimplePattern* pattern = sequencer->get_pattern(index);
		if (pattern != nullptr && !pattern->is_locked())
			return false;
	}
	return true;
}

inline void lane_lock_set_all_patterns(BaseSequencer* sequencer, bool locked) {
	if (sequencer == nullptr)
		return;
	for (uint8_t index = 0; index < sequencer->get_number_patterns(); ++index) {
		SimplePattern* pattern = sequencer->get_pattern(index);
		if (pattern != nullptr)
			pattern->set_locked(locked);
	}
}
