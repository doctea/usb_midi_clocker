#pragma once

// Serial console commands for lane mute and solo: for inspecting and debugging. The APC40's Activator
// and Solo buttons and the Session menu page are the main way to use them (docs/session-mute.md).

#include "Config.h"

#ifdef ENABLE_SESSION

#include <stdlib.h>
#include <string.h>
#include <shared_debug.h>

#include "session/session_mutes.h"

namespace session_mutes_console {

	inline void print_help() {
		Serial_println("    mutes - which lanes are muted and soloed, and how many connections that silences");
		Serial_println("    mute <lane 1-8> [bar] - like Activator: mute or unmute now, or at the next bar");
		Serial_println("    solo <lane 1-8> [add] [bar] - like tapping Solo: solo just this lane, or unsolo it if soloed;");
		Serial_println("        add: solo or unsolo this lane, leaving the others (like pressing it while holding another)");
	}

	inline void print_state() {
		for (uint8_t lane = 0; lane < SessionMutes::lane_count; ++lane) {
			const char* label = session_lanes.lane_label(lane);
			if (label[0] == '\0')
				label = "(empty)";
			Serial_printf(
				"  lane %u: %-20s %s%s%s%s\n",
				static_cast<unsigned>(lane + 1),
				label,
				session_mutes.muted(lane) ? "muted" : "active",
				session_mutes.soloed(lane) ? ", soloed" : "",
				session_mutes.mute_waiting(lane) ? ", mute changes at the bar" : "",
				session_mutes.solo_waiting(lane) ? ", solo changes at the bar" : ""
			);
		}
		Serial_printf("%u connections silenced\n", static_cast<unsigned>(session_mutes.silenced_count()));
	}

	// command is "mute" or "solo", then "<lane>", and optionally "add" (solo only) and "bar"
	inline bool execute(const char* command, const char* lane_text, const char* rest) {
		const int lane_number = atoi(lane_text);
		if (
			lane_number < 1
			|| lane_number > SessionMutes::lane_count
		) {
			Serial_printf("Usage: %s <lane 1-8> [add] [bar]\n", command);
			return true;
		}
		const uint8_t lane = static_cast<uint8_t>(lane_number - 1);
		const bool at_bar = strstr(rest, "bar") != nullptr;
		if (strcmp(command, "mute") == 0)
			session_mutes.press_mute(lane, at_bar);
		else if (strstr(rest, "add") != nullptr)
			session_mutes.set_soloed(lane, !session_mutes.soloed(lane), at_bar);
		else {
			session_mutes.press_solo(lane, at_bar);
			session_mutes.release_solo(lane);
		}
		print_state();
		return true;
	}
}

#endif
