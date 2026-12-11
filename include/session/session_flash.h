#pragma once

// One look for every message about a lane: a small "Lane 2" heading (with an optional note on the
// right, e.g. "1/3"), the lane's behaviour in large text, then the message, all in the lane's colour.
//
//   | Lane 2              1/3 |
//   | EUCLIDIAN RHYTHMS       |
//   |---------------------------|
//   |          muted          |
//
// A newer message with the same key replaces the last one. Without a screen these do nothing.

#include "Config.h"

#ifdef ENABLE_SESSION

#include <stdint.h>
#include <stdio.h>
#include "session/session_lanes.h"
#ifdef ENABLE_SCREEN
	#include "menu_flash.h"
#endif

#ifdef ENABLE_SCREEN
	// The message, ready to send; callers can change how it's drawn (e.g. max_text_size) first.
	inline MenuFlashMessage lane_flash_message(
		uint8_t lane,
		const char* text,
		uint32_t update_key,
		const char* corner = nullptr
	) {
		char source[MENU_FLASH_SOURCE_MAX];
		snprintf(source, sizeof(source), "Lane %u", static_cast<unsigned>(lane + 1));
		MenuFlashMessage message(
			source,
			text,
			DEFAULT_FLASH_MESSAGE_MS,
			session_lanes.lane_colour(lane, C_WHITE)
		);
		const char* label = session_lanes.lane_label(lane);
		if (label[0] == '\0')
			label = "(empty)";
		message.set_title(label, corner);
		message.update_key = update_key;
		message.wide = true;
		return message;
	}
#endif

inline void flash_lane(uint8_t lane, const char* text, uint32_t update_key) {
	#ifdef ENABLE_SCREEN
		message_flash(lane_flash_message(lane, text, update_key));
	#else
		(void)lane;
		(void)text;
		(void)update_key;
	#endif
}

#endif
