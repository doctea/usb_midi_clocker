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
#include "behaviours/behaviour_base.h"

namespace session_console {

	inline void print_status() {
		Serial_printf("Session lanes (selected: %u)\n", static_cast<unsigned>(session_lanes.selected() + 1));
		for (uint8_t lane = 0; lane < SessionLanes::lane_count; ++lane) {
			const char* label = session_lanes.lane_label(lane);
			if (label[0] == '\0')
				label = "-";
			const char* marker = " ";
			if (lane == session_lanes.selected())
				marker = ">";
			const char* lock = "";
			const LaneLock lane_lock = session_lanes.lane_lock(lane);
			if (lane_lock == LaneLock::Frozen)
				lock = " [frozen]";
			else if (lane_lock == LaneLock::Locked)
				lock = " [locked]";
			Serial_printf("  %s lane %u: %s%s\n", marker, static_cast<unsigned>(lane + 1), label, lock);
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
			const int lane = atoi(arguments);
			if (lane < 1 || lane > SessionLanes::lane_count) {
				Serial_println("Usage: lanes select <lane 1-8>");
				return true;
			}
			session_lanes.select(static_cast<uint8_t>(lane - 1));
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
			char* rest = nullptr;
			const long lane = strtol(arguments, &rest, 10);
			while (rest != nullptr && isspace(static_cast<unsigned char>(*rest)))
				++rest;
			if (lane < 1 || lane > SessionLanes::lane_count) {
				Serial_println("Usage: lanes lock <lane 1-8> [off|freeze|lock]");
				return true;
			}
			const uint8_t index = static_cast<uint8_t>(lane - 1);
			if (!session_lanes.lane_lock_supported(index)) {
				Serial_printf("lanes: lane %li has nothing to lock\n", lane);
				return true;
			}
			if (rest == nullptr || rest[0] == '\0')
				session_lanes.press_lane_lock(index, false);
			else if (strcmp(rest, "off") == 0)
				session_lanes.set_lane_lock(index, LaneLock::Unlocked);
			else if (strcmp(rest, "freeze") == 0)
				session_lanes.set_lane_lock(index, LaneLock::Frozen);
			else if (strcmp(rest, "lock") == 0)
				session_lanes.set_lane_lock(index, LaneLock::Locked);
			else {
				Serial_println("Usage: lanes lock <lane 1-8> [off|freeze|lock]");
				return true;
			}
			print_status();
			return true;
		}
		if (strcmp(subcommand, "assign") == 0) {
			char* rest = nullptr;
			const long lane = strtol(arguments, &rest, 10);
			while (rest != nullptr && isspace(static_cast<unsigned char>(*rest)))
				++rest;
			int8_t candidate_index = SessionLanes::no_candidate;
			if (
				lane < 1
				|| lane > SessionLanes::lane_count
				|| rest == nullptr
				|| rest[0] == '\0'
				|| !parse_candidate(rest, candidate_index)
			) {
				Serial_println("Usage: lanes assign <lane 1-8> <candidate number|behaviour label|none>");
				return true;
			}
			session_lanes.assign(static_cast<uint8_t>(lane - 1), candidate_index);
			print_status();
			return true;
		}

		Serial_printf("lanes: unknown command '%s'\n", subcommand);
		print_help();
		return true;
	}

}

#endif
