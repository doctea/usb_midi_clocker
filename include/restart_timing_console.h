#pragma once

// Serial console: the restart timing report, printed after each restart (usb/multi_usb_handlers.cpp)
//   restarttiming on|off   turn the report on or off
//   restarttiming          say whether it's on

#include <string.h>
#include <shared_debug.h>

void set_restart_timing_report(bool on);
bool is_restart_timing_report();

inline void print_restart_timing_help() {
	Serial_println("    restarttiming [on|off] - Report how long each restart takes, and where the time goes");
}

inline bool execute_restart_timing_command(const char *action) {
	if (strcmp(action, "on") == 0) {
		set_restart_timing_report(true);
	}
	else if (strcmp(action, "off") == 0) {
		set_restart_timing_report(false);
	}
	else if (action[0] != '\0') {
		print_restart_timing_help();
		return false;
	}
	if (is_restart_timing_report()) {
		Serial_println("Restart timing report: on");
	}
	else {
		Serial_println("Restart timing report: off");
	}
	return true;
}
