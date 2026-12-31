#pragma once

// The project's modulation to save: what's playing, except the settings in `on_top` (the ones a scene
// has put there), which keep the project's value. Used by session_scene_context.cpp.
//
// The result lists its settings in the project's order. That matters for speed: comparing two sets
// in the same order takes one step per setting, and otherwise a search for each.

#include <stddef.h>
#include <algorithm>
#include "saveloadlib.h"

// result: replaced. live: what's playing, without the settings in on_top. False if out of memory.
inline bool merge_project_modulation(
	SL_SnapshotSet& result,
	const SL_SnapshotSet& project,
	const SL_SnapshotSet& on_top,
	const SL_SnapshotSet& live
) {
	if (!result.replace_with_transition(project, &on_top, &live))
		return false;

	// The project's values are all at the end now, still in order: move each back to its place.
	size_t place = 0;
	for (size_t index = live.count; index < result.count; ++index) {
		const SL_SnapshotEntry& moved = result.entries[index];
		while (
			place < project.count
			&& (
				project.entries[place].owner != moved.owner
				|| project.entries[place].setting != moved.setting
			)
		)
			++place;
		if (place >= index)
			break;		// the rest are in place already, or the project's order is unknown
		std::rotate(
			result.entries + place,
			result.entries + index,
			result.entries + index + 1
		);
	}
	return true;
}
