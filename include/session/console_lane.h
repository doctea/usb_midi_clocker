#pragma once

// For the Session console commands (lanes, clips, mute, solo): "<lane 1-8>" at the start of the
// arguments, as a lane index. rest, if given, is set to what follows it, spaces skipped.

#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include "session/session_lanes.h"

inline bool parse_console_lane(const char* text, uint8_t& lane, const char** rest = nullptr) {
	char* end = nullptr;
	const long number = strtol(text, &end, 10);
	if (
		end == text
		|| number < 1
		|| number > SessionLanes::lane_count
	)
		return false;
	lane = static_cast<uint8_t>(number - 1);
	if (rest != nullptr) {
		while (isspace(static_cast<unsigned char>(*end)))
			++end;
		*rest = end;
	}
	return true;
}
