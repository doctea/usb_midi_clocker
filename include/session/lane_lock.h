#pragma once

// Lane-lock helpers shared by the sequencer-based behaviours (EucDrums, FlexiArp, Turing):
// locking a lane locks every pattern in its sequencer, using the patterns' own lock.

#include "behaviours/behaviour_base.h"
#include "sequencer/Base/Sequencer.h"

// Unlocked unless every pattern is locked; Locked when they all let modulation through, otherwise Frozen.
inline LaneLock lane_lock_get(BaseSequencer* sequencer) {
	if (sequencer == nullptr || sequencer->get_number_patterns() == 0)
		return LaneLock::Unlocked;
	bool all_allow_modulation = true;
	for (uint8_t index = 0; index < sequencer->get_number_patterns(); ++index) {
		SimplePattern* pattern = sequencer->get_pattern(index);
		if (pattern == nullptr)
			continue;
		if (!pattern->is_locked())
			return LaneLock::Unlocked;
		if (!pattern->get_lock_allows_modulation())
			all_allow_modulation = false;
	}
	if (all_allow_modulation)
		return LaneLock::Locked;
	return LaneLock::Frozen;
}

inline void lane_lock_set(BaseSequencer* sequencer, LaneLock lock) {
	if (sequencer == nullptr)
		return;
	for (uint8_t index = 0; index < sequencer->get_number_patterns(); ++index) {
		SimplePattern* pattern = sequencer->get_pattern(index);
		if (pattern == nullptr)
			continue;
		if (lock == LaneLock::Unlocked) {
			pattern->set_locked(false);
			pattern->set_lock_allows_modulation(false);	// so a later plain lock means freeze again
		} else {
			pattern->set_lock_allows_modulation(lock == LaneLock::Locked);
			pattern->set_locked(true);
		}
	}
}
