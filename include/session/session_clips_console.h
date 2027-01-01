#pragma once

// Serial console commands for Session clips: for inspecting and debugging. The pads are the main way
// to use clips (docs/session-clips.md).

#include "Config.h"

#ifdef ENABLE_SESSION

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <shared_debug.h>

#include "saveloadlib.h"
#include "session/session_clips.h"
#include "session/console_lane.h"

namespace session_clips_console {

	inline void print_help() {
		Serial_println("    clips - show the clip grid (. empty, o stored, q queued for the bar, Q for the phrase or scene, P playing, * playing but tweaked) and memory used");
		Serial_println("    clips press <lane 1-8> <row 1-10> [phrase] - like tapping that pad (store if empty, else launch at the bar), or holding it");
		Serial_println("    clips store <lane 1-8> <row 1-10> - like Shift + pad: store the lane there");
		Serial_println("    clips stop <lane 1-8> - like Clip Stop: go home at the bar");
		Serial_println("    clips letgo <lane 1-8> - like Shift + Clip Stop: keep the sound, stop following clips");
		Serial_println("    clips clear <lane 1-8> <row 1-10> - delete a clip");
		Serial_println("    clips info <lane 1-8> <row 1-10> - the settings a clip holds (* = differs from the lane now)");
		Serial_println("    clips scope <lane 1-8> - the lane's scene settings that clips leave alone (no SL_SCOPE_CLIP)");
		Serial_println("    clips unstored - lanes tweaked since their clip launched (a project reload would lose those tweaks)");
		Serial_println("    clips keep - store each of those lanes into its playing pad, as Shift + pad would");
	}

	inline char pad_symbol(ClipPadState state) {
		switch (state) {
			case ClipPadState::stored:
				return 'o';
			case ClipPadState::queued:
				return 'q';
			case ClipPadState::queued_phrase:
				return 'Q';
			case ClipPadState::playing:
				return 'P';
			case ClipPadState::playing_changed:
				return '*';
			case ClipPadState::empty:
				break;
		}
		return '.';
	}

	inline void print_grid() {
		Serial_println("Clips (rows down, lanes across):");
		Serial_println("        1 2 3 4 5 6 7 8");
		for (uint8_t row = 0; row < SessionClips::row_count; ++row) {
			char line[32];
			int used = snprintf(line, sizeof(line), "  %2u   ", static_cast<unsigned>(row + 1));
			for (uint8_t lane = 0; lane < SessionClips::lane_count; ++lane) {
				if (
					used < 0
					|| used + 2 >= static_cast<int>(sizeof(line))
				)
					break;
				line[used++] = ' ';
				line[used++] = pad_symbol(session_clips.state(lane, row));
				line[used] = '\0';
			}
			Serial_println(line);
		}
		for (uint8_t lane = 0; lane < SessionClips::lane_count; ++lane) {
			if (session_clips.stop_queued(lane))
				Serial_printf("  %s: Clip Stop queued\n", SessionLanes::lane_name(lane));
		}
		Serial_printf(
			"%u clips, %u bytes\n",
			static_cast<unsigned>(session_clips.clip_count()),
			static_cast<unsigned>(session_clips.bytes_used())
		);
		Serial_printf(
			"clip memory: %u of %u bytes used, biggest free piece %u\n",
			static_cast<unsigned>(session_clip_pool_used()),
			static_cast<unsigned>(session_clip_pool_size()),
			static_cast<unsigned>(session_clip_pool_largest_free())
		);
	}

	inline void print_info(uint8_t lane, int8_t row) {
		const SL_SnapshotSet* clip = session_clips.snapshot(lane, row);
		if (clip == nullptr) {
			Serial_printf("%s clip %i: empty\n", SessionLanes::lane_name(lane), row + 1);
			return;
		}
		Serial_printf(
			"%s clip %i: %u settings\n",
			SessionLanes::lane_name(lane),
			row + 1,
			static_cast<unsigned>(clip->count)
		);
		for (size_t index = 0; index < clip->count; ++index) {
			const SL_SnapshotEntry& entry = clip->entries[index];
			const char* owner = "";
			if (entry.owner != nullptr && entry.owner->get_path_segment() != nullptr)
				owner = entry.owner->get_path_segment();
			// * = the lane's live value differs (what makes a playing pad pulse, for scene settings)
			const SL_SnapshotValue value{entry.bytes, entry.size, entry.size};
			const char* differs = "";
			if (!entry.setting->snapshot_matches(value))
				differs = " *";
			Serial_printf(
				"  %s / %s (%u bytes)%s\n",
				owner,
				entry.setting->label,
				static_cast<unsigned>(entry.size),
				differs
			);
		}
	}

	// Settings under host that a scene saves but a clip leaves alone; returns how many
	inline unsigned print_left_out(ISaveableSettingHost* host, uint8_t depth = 0) {
		if (
			host == nullptr
			|| depth >= 32
		)
			return 0;
		unsigned count = 0;
		for (uint8_t index = 0; index < host->setting_count; ++index) {
			const ISaveableSettingHost::SettingEntry& slot = host->settings[index];
			if (
				slot.setting == nullptr
				|| !(slot.mask & SL_SCOPE_SCENE)
				|| (slot.mask & SL_SCOPE_CLIP)
			)
				continue;
			Serial_printf("  %s / %s\n", host->get_path_segment(), slot.setting->label);
			++count;
		}
		for (uint8_t index = 0; index < host->child_count; ++index)
			count += print_left_out(host->children[index].host, depth + 1);
		return count;
	}

	inline void print_scope(uint8_t lane) {
		DeviceBehaviourUltimateBase* behaviour = session_lanes.behaviour(lane);
		if (behaviour == nullptr) {
			Serial_printf("%s: nothing on this lane\n", SessionLanes::lane_name(lane));
			return;
		}
		Serial_printf(
			"%s (%s): saved with the scene, left alone by clips:\n",
			SessionLanes::lane_name(lane),
			session_lanes.lane_title(lane)
		);
		const unsigned count = print_left_out(behaviour);
		Serial_printf("%u settings\n", count);
	}

	// "<lane> <row>", both counted from 1
	inline bool parse_lane_row(const char* text, uint8_t& lane, int8_t& row) {
		const char* rest = "";
		if (!parse_console_lane(text, lane, &rest))
			return false;
		const int row_number = atoi(rest);
		if (
			row_number < 1
			|| row_number > SessionClips::row_count
		)
			return false;
		row = static_cast<int8_t>(row_number - 1);
		return true;
	}

	inline bool execute(const char* subcommand, const char* arguments) {
		if (subcommand[0] == '\0') {
			print_grid();
			return true;
		}
		if (strcmp(subcommand, "help") == 0) {
			print_help();
			return true;
		}
		if (
			strcmp(subcommand, "stop") == 0
			|| strcmp(subcommand, "letgo") == 0
		) {
			uint8_t lane = 0;
			if (!parse_console_lane(arguments, lane)) {
				Serial_printf("Usage: clips %s <lane 1-8>\n", subcommand);
				return true;
			}
			if (strcmp(subcommand, "stop") == 0)
				session_clips.stop(lane);
			else
				session_clips.let_go(lane);
			print_grid();
			return true;
		}
		if (strcmp(subcommand, "unstored") == 0) {
			Serial_printf("%u lanes have tweaks not stored in their playing pad or the project\n", static_cast<unsigned>(session_clips.unstored_lane_count()));
			print_grid();
			return true;
		}
		if (strcmp(subcommand, "keep") == 0) {
			Serial_printf("Stored %u lanes into their playing pads\n", static_cast<unsigned>(session_clips.store_unstored()));
			return true;
		}
		if (strcmp(subcommand, "scope") == 0) {
			uint8_t lane = 0;
			if (!parse_console_lane(arguments, lane)) {
				Serial_println("Usage: clips scope <lane 1-8>");
				return true;
			}
			print_scope(lane);
			return true;
		}

		uint8_t lane = 0;
		int8_t row = 0;
		if (!parse_lane_row(arguments, lane, row)) {
			print_help();
			return true;
		}
		if (strcmp(subcommand, "press") == 0) {
			// a tap, or with "phrase" a long press
			const bool hold = strstr(arguments, "phrase") != nullptr;
			session_clips.press(lane, row, false);
			if (hold)
				session_clips.held(lane, row);
			session_clips.released(lane, row, hold);
		} else if (strcmp(subcommand, "store") == 0) {
			session_clips.press(lane, row, true);
		} else if (strcmp(subcommand, "clear") == 0) {
			session_clips.clear(lane, row);
		} else if (strcmp(subcommand, "info") == 0) {
			print_info(lane, row);
			return true;
		} else {
			print_help();
			return true;
		}
		print_grid();
		return true;
	}
}

#endif
