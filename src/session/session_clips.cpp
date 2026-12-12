#include "session/session_clips.h"

#ifdef ENABLE_SESSION

#include <Arduino.h>
#include <shared_debug.h>
#include "bpm.h"
#include "session/bar_due.h"
#include "saveloadlib.h"
#include "behaviours/behaviour_base.h"
#include "session/session_flash.h"

SessionClips session_clips;

// What a clip holds: the lane's settings tagged SL_SCOPE_CLIP, i.e. its sound and its variation (a
// Euclidean lane's "Variation", a Turing pattern's notes). Settings a clip must not change (lock and
// freeze, modulation slots, parameter ranges, wiring) are saved per scene without that tag.
// "clips scope <lane>" lists them.
static constexpr sl_scope_t clip_scope = SL_SCOPE_CLIP;

// Clips can add up, so they go in PSRAM when the board has it (extmem_malloc falls back to RAM).
static void* clip_alloc(size_t size) {
	#if defined(ARDUINO_TEENSY41)
		return extmem_malloc(size);
	#else
		return malloc(size);
	#endif
}

static void clip_free(void* memory) {
	#if defined(ARDUINO_TEENSY41)
		extmem_free(memory);
	#else
		free(memory);
	#endif
}

static size_t snapshot_bytes(const SL_SnapshotSet* snapshot) {
	if (snapshot == nullptr)
		return 0;
	size_t bytes = sizeof(SL_SnapshotSet);
	for (size_t index = 0; index < snapshot->count; ++index)
		bytes += sizeof(SL_SnapshotEntry) + snapshot->entries[index].size;
	return bytes;
}

// e.g. "clip 3 stored", under the lane's heading; one message, replaced by the next
static void flash_clip_message(uint8_t lane, const char* format, int row = 0) {
	static constexpr uint32_t clip_message_key = 0x434c4950u;	// "CLIP"
	char text[48];
	snprintf(text, sizeof(text), format, row + 1);
	flash_lane(lane, text, clip_message_key);
}

static BarDue clip_bar;

bool SessionClips::valid(uint8_t lane, int8_t row) {
	return lane < lane_count
		&& row >= 0
		&& row < row_count;
}

void SessionClips::press(uint8_t lane, int8_t row, bool shifted) {
	if (!valid(lane, row))
		return;
	if (session_lanes.behaviour(lane) == nullptr) {
		this->empty_lane_notice.post(lane);
		return;
	}
	if (lanes[lane].press(row, has_clip(lane, row), shifted) == ClipLane::PressResult::store)
		store_requests[lane] = row;
}

void SessionClips::held(uint8_t lane, int8_t row) {
	if (!valid(lane, row))
		return;
	lanes[lane].held(row);
}

void SessionClips::released(uint8_t lane, int8_t row, bool was_held) {
	if (!valid(lane, row))
		return;
	lanes[lane].released(row, was_held);
}

void SessionClips::stop(uint8_t lane) {
	if (lane >= lane_count)
		return;
	lanes[lane].stop();
}

void SessionClips::let_go(uint8_t lane) {
	if (lane >= lane_count)
		return;
	lanes[lane].let_go();
	let_go_requests[lane] = true;		// home is freed from loop()
}

void SessionClips::clear(uint8_t lane, int8_t row) {
	if (!valid(lane, row))
		return;
	if (clips[lane][row] == nullptr)
		return;
	const bool was_playing = lanes[lane].launched_row() == row;
	lanes[lane].cleared(row);
	delete clips[lane][row];
	clips[lane][row] = nullptr;
	if (was_playing)
		drop_home(lane);
}

bool SessionClips::has_clip(uint8_t lane, int8_t row) const {
	if (!valid(lane, row))
		return false;
	return clips[lane][row] != nullptr;
}

ClipPadState SessionClips::state(uint8_t lane, int8_t row) const {
	if (!valid(lane, row))
		return ClipPadState::empty;
	return lanes[lane].state(row, has_clip(lane, row));
}

bool SessionClips::playing(uint8_t lane) const {
	if (lane >= lane_count)
		return false;
	return lanes[lane].launched_row() != ClipLane::none;
}

bool SessionClips::stop_queued(uint8_t lane) const {
	if (lane >= lane_count)
		return false;
	return lanes[lane].stop_queued();
}

const SL_SnapshotSet* SessionClips::snapshot(uint8_t lane, int8_t row) const {
	if (!valid(lane, row))
		return nullptr;
	return clips[lane][row];
}

uint16_t SessionClips::clip_count() const {
	uint16_t count = 0;
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		for (uint8_t row = 0; row < row_count; ++row) {
			if (clips[lane][row] != nullptr)
				++count;
		}
	}
	return count;
}

size_t SessionClips::bytes_used() const {
	size_t bytes = 0;
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		bytes += snapshot_bytes(homes[lane]);
		for (uint8_t row = 0; row < row_count; ++row)
			bytes += snapshot_bytes(clips[lane][row]);
	}
	return bytes;
}

size_t SessionClips::setting_count(uint8_t lane, int8_t row) const {
	if (!has_clip(lane, row))
		return 0;
	return clips[lane][row]->count;
}

void SessionClips::forget_lane(uint8_t lane) {
	for (uint8_t row = 0; row < row_count; ++row) {
		delete clips[lane][row];
		clips[lane][row] = nullptr;
	}
	drop_home(lane);
	lanes[lane].reset();
	store_requests[lane] = ClipLane::none;
}

void SessionClips::store(uint8_t lane, int8_t row) {
	DeviceBehaviourUltimateBase* behaviour = session_lanes.behaviour(lane);
	if (behaviour == nullptr)
		return;

	SL_SnapshotSet* clip = new SL_SnapshotSet(clip_alloc, clip_free);
	if (!clip->capture_host(behaviour, clip_scope)) {
		delete clip;
		Warn_printf(F("Clips: couldn't store %s clip %i (out of memory?)\n"), SessionLanes::lane_name(lane), row + 1);
		flash_clip_message(lane, "clip %i: couldn't store", row);
		return;
	}
	delete clips[lane][row];
	clips[lane][row] = clip;
	owners[lane] = behaviour;
	flash_clip_message(lane, "clip %i stored", row);
}

bool SessionClips::keep_home(uint8_t lane) {
	drop_home(lane);
	DeviceBehaviourUltimateBase* behaviour = session_lanes.behaviour(lane);
	if (behaviour == nullptr)
		return false;
	SL_SnapshotSet* home = new SL_SnapshotSet(clip_alloc, clip_free);
	if (!home->capture_host(behaviour, clip_scope)) {
		delete home;
		Warn_printf(F("Clips: couldn't keep %s's settings for Clip Stop (out of memory?)\n"), SessionLanes::lane_name(lane));
		return false;
	}
	homes[lane] = home;
	return true;
}

// The behaviour unlocks for the apply, so a locked or frozen lane takes the clip, then locks again.
void SessionClips::apply(uint8_t lane, SL_SnapshotSet* clip) {
	if (clip == nullptr)
		return;
	DeviceBehaviourUltimateBase* behaviour = session_lanes.behaviour(lane);
	if (behaviour == nullptr)
		return;
	behaviour->begin_clip_launch();
	if (!clip->apply_strict())
		Warn_printf(F("Clips: couldn't apply all of %s's clip\n"), SessionLanes::lane_name(lane));
	behaviour->end_clip_launch();
}

void SessionClips::drop_home(uint8_t lane) {
	delete homes[lane];
	homes[lane] = nullptr;
}

void SessionClips::loop() {
	uint8_t empty_lane;
	if (this->empty_lane_notice.take(empty_lane))
		flash_clip_message(empty_lane, "nothing on this lane");

	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		// clips belong to the behaviour they were stored from
		DeviceBehaviourUltimateBase* behaviour = session_lanes.behaviour(lane);
		if (
			owners[lane] != nullptr
			&& owners[lane] != behaviour
		) {
			forget_lane(lane);
			owners[lane] = nullptr;
			flash_clip_message(lane, "clips cleared (new behaviour)");
		}

		// (a launch queued since then keeps a new home at the bar)
		if (let_go_requests[lane]) {
			let_go_requests[lane] = false;
			drop_home(lane);
		}

		if (store_requests[lane] != ClipLane::none) {
			const int8_t row = store_requests[lane];
			store_requests[lane] = ClipLane::none;
			store(lane, row);
		}
	}

	bool on_phrase = false;
	if (!clip_bar.due(on_phrase))
		return;

	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		if (!lanes[lane].waiting())
			continue;
		switch (lanes[lane].bar(on_phrase)) {
			case ClipLane::BarResult::launch_from_home:
				keep_home(lane);
				apply(lane, clips[lane][lanes[lane].launched_row()]);
				break;
			case ClipLane::BarResult::launch:
				apply(lane, clips[lane][lanes[lane].launched_row()]);
				break;
			case ClipLane::BarResult::go_home:
				apply(lane, homes[lane]);
				drop_home(lane);
				flash_clip_message(lane, "home");
				break;
			case ClipLane::BarResult::nothing:
				break;
		}
	}
}

#endif
