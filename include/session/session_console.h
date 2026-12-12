#pragma once

// Serial console commands for Session lanes: inspect, assign and select.

#include "Config.h"

#ifdef ENABLE_SESSION

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <shared_debug.h>

#include "session/session_lanes.h"
#include "session/console_lane.h"
#include "behaviours/behaviour_base.h"

namespace session_console {

	inline void print_status() {
		Serial_printf("Session lanes (selected: %u)\n", static_cast<unsigned>(session_lanes.selected() + 1));
		for (uint8_t lane = 0; lane < SessionLanes::lane_count; ++lane) {
			const char* marker = " ";
			if (lane == session_lanes.selected())
				marker = ">";
			const char* lock = "";
			if (session_lanes.lane_lock(lane) != LaneLock::Unlocked)
				lock = lane_lock_name(session_lanes.lane_lock(lane));
			Serial_printf(
				"  %s %s: %s %s\n",
				marker,
				SessionLanes::lane_name(lane),
				session_lanes.lane_title(lane),
				lock
			);
		}
	}

	inline void print_candidates() {
		Serial_println("Behaviours that can go on a lane:");
		for (uint8_t index = 0; index < session_lanes.candidate_count(); ++index) {
			const LaneCandidate* candidate = session_lanes.candidate(index);
			const char* role = "generator";
			if (candidate->role == LaneRole::Destination)
				role = "destination";
			Serial_printf("  %u: %s (%s)\n", static_cast<unsigned>(index + 1), candidate->behaviour->get_label(), role);
		}
	}

	inline void print_help() {
		Serial_println("  == session lane commands ==");
		Serial_println("    lanes - show lane assignments and the selected lane");
		Serial_println("    lanes candidates - list behaviours that can go on a lane");
		Serial_println("    lanes assign <lane 1-8> <candidate number|behaviour label|none> - put a behaviour on a lane");
		Serial_println("    lanes select <lane 1-8> - select a lane");
		Serial_println("    lanes lock <lane 1-8> [off|lock|freeze] - set a lane's lock; no option = press Record Arm");
		Serial_println("      lock = keep the current variation (knobs and modulation still work); freeze = nothing changes");
		Serial_println("    lanes page - like the APC40 Session button: the menu's next page for the selected lane's knob bank");
		Serial_println("    lanes page back - like Shift + Session: back to where the menu was");
	}

	// Accepts a candidate number from `lanes candidates`, a behaviour label, or "none".
	inline bool parse_candidate(const char* text, int8_t& candidate_index) {
		if (strcmp(text, "none") == 0) {
			candidate_index = SessionLanes::no_candidate;
			return true;
		}
		if (isdigit(static_cast<unsigned char>(text[0]))) {
			const int number = atoi(text);
			if (number < 1 || number > session_lanes.candidate_count())
				return false;
			candidate_index = static_cast<int8_t>(number - 1);
			return true;
		}
		candidate_index = session_lanes.find_candidate(text);
		return candidate_index != SessionLanes::no_candidate;
	}

	inline bool execute(const char* subcommand, const char* arguments) {
		if (subcommand[0] == '\0' || strcmp(subcommand, "status") == 0) {
			print_status();
			return true;
		}
		if (strcmp(subcommand, "help") == 0) {
			print_help();
			return true;
		}
		if (strcmp(subcommand, "candidates") == 0) {
			print_candidates();
			return true;
		}
		if (strcmp(subcommand, "select") == 0) {
			uint8_t lane = 0;
			if (!parse_console_lane(arguments, lane)) {
				Serial_println("Usage: lanes select <lane 1-8>");
				return true;
			}
			session_lanes.select(lane);
			print_status();
			return true;
		}
		if (strcmp(subcommand, "page") == 0) {
			if (strcmp(arguments, "back") == 0)
				session_lanes.request_menu_page_back();
			else
				session_lanes.request_menu_page_next();
			return true;
		}
		if (strcmp(subcommand, "lock") == 0) {
			uint8_t lane = 0;
			const char* rest = "";
			if (!parse_console_lane(arguments, lane, &rest)) {
				Serial_println("Usage: lanes lock <lane 1-8> [off|freeze|lock]");
				return true;
			}
			if (!session_lanes.lane_lock_supported(lane)) {
				Serial_printf("lanes: %s has nothing to lock\n", SessionLanes::lane_name(lane));
				return true;
			}
			if (rest[0] == '\0')
				session_lanes.press_lane_lock(lane, false);
			else if (strcmp(rest, "off") == 0)
				session_lanes.set_lane_lock(lane, LaneLock::Unlocked);
			else if (strcmp(rest, "freeze") == 0)
				session_lanes.set_lane_lock(lane, LaneLock::Frozen);
			else if (strcmp(rest, "lock") == 0)
				session_lanes.set_lane_lock(lane, LaneLock::Locked);
			else {
				Serial_println("Usage: lanes lock <lane 1-8> [off|freeze|lock]");
				return true;
			}
			print_status();
			return true;
		}
		if (strcmp(subcommand, "assign") == 0) {
			uint8_t lane = 0;
			const char* rest = "";
			int8_t candidate_index = SessionLanes::no_candidate;
			if (
				!parse_console_lane(arguments, lane, &rest)
				|| rest[0] == '\0'
				|| !parse_candidate(rest, candidate_index)
			) {
				Serial_println("Usage: lanes assign <lane 1-8> <candidate number|behaviour label|none>");
				return true;
			}
			session_lanes.assign(lane, candidate_index);
			print_status();
			return true;
		}

		Serial_printf("lanes: unknown command '%s'\n", subcommand);
		print_help();
		return true;
	}

}

#endif
