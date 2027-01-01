#pragma once

// Lane-lock helpers shared by the sequencer-based behaviours (EucDrums, FlexiArp, Turing).
// Freeze uses the patterns' own lock: every pattern is locked, so nothing about them changes.
// Lock (Euclidean sequencers only) uses the sequencer's seed lock: each phrase replays the same
// mutations, so the current variation is kept while modulation and knob edits still work.

#include "behaviours/behaviour_base.h"
#include "sequencer/Base/Sequencer.h"
#include "sequencer/Euclidian.h"

// Frozen only when every pattern is locked.
inline bool lane_frozen_get(BaseSequencer* sequencer) {
	if (sequencer == nullptr || sequencer->get_number_patterns() == 0)
		return false;
	for (uint8_t index = 0; index < sequencer->get_number_patterns(); ++index) {
		SimplePattern* pattern = sequencer->get_pattern(index);
		if (pattern == nullptr)
			continue;
		if (!pattern->is_locked())
			return false;
	}
	return true;
}

inline void lane_frozen_set(BaseSequencer* sequencer, bool frozen) {
	if (sequencer == nullptr)
		return;
	for (uint8_t index = 0; index < sequencer->get_number_patterns(); ++index) {
		SimplePattern* pattern = sequencer->get_pattern(index);
		if (pattern == nullptr)
			continue;
		pattern->set_lock_allows_modulation(false);		// a locked pattern is fully frozen
		pattern->set_locked(frozen);
	}
}

// Freeze only (e.g. Turing): Locked is treated as Frozen.
inline LaneLock lane_lock_get(BaseSequencer* sequencer) {
	if (lane_frozen_get(sequencer))
		return LaneLock::Frozen;
	return LaneLock::Unlocked;
}

inline void lane_lock_set(BaseSequencer* sequencer, LaneLock lock) {
	lane_frozen_set(sequencer, lock != LaneLock::Unlocked);
}

// Euclidean sequencers: freeze also keeps the seed locked, so unfreezing back to Lock keeps the variation.
inline LaneLock lane_lock_get(EuclidianSequencer* sequencer) {
	if (sequencer == nullptr)
		return LaneLock::Unlocked;
	if (lane_frozen_get(sequencer))
		return LaneLock::Frozen;
	if (sequencer->is_euclidian_seed_lock())
		return LaneLock::Locked;
	return LaneLock::Unlocked;
}

inline void lane_lock_set(EuclidianSequencer* sequencer, LaneLock lock) {
	if (sequencer == nullptr)
		return;
	sequencer->set_euclidian_seed_lock(lock != LaneLock::Unlocked);
	lane_frozen_set(sequencer, lock == LaneLock::Frozen);
}
