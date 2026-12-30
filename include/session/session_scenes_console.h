#pragma once

// Serial console commands for scenes (song sections): see what's playing and queued, queue one.

#include "Config.h"

#ifdef ENABLE_PROGRESSION

#include <stdlib.h>
#include <string.h>
#include <shared_debug.h>

#include "session/session_scenes.h"
#include "session/session_scene_context.h"

namespace session_scenes_console {

	inline void print_help() {
		Serial_println("    scene - show the scenes (song sections): which is playing, which is queued");
		Serial_println("    scene <1-10> [2] [only] - queue that scene for the end of the phrase (or of the 2-phrase cycle), with that row's clips, or cancel it if it's queued (like Scene Launch); \"only\": without the clips (like Stop All Clips + Scene Launch)");
		Serial_println("    scene cancel - cancel the queued scene");
		#ifdef SESSION_SCENE_CONTEXTS
			Serial_println("    scene info [1-10] - scenes' modulation: how many settings each changes, or what that one changes");
			Serial_println("    scene store <1-10> - that scene keeps how modulation differs from the project now (like Shift + Scene Launch)");
			Serial_println("    scene clear <1-10|all> - that scene (or every scene) forgets its modulation; the sound doesn't change (like holding Clip Stop + Scene Launch)");
		#endif
	}

	inline void print_status() {
		const int8_t current = scene_current();
		const int8_t queued = scene_queued();
		Serial_printf("Scenes: playing %i %s, queued %i %s\n", current + 1, scene_name(current), queued + 1, scene_name(queued));
		for (uint8_t section = 0; section < scene_count(); ++section) {
			const char* state = "";
			switch (scene_led(section)) {
				case SceneLed::current:
					state = "  <- playing";
					break;
				case SceneLed::queued:
					state = "  <- queued";
					break;
				case SceneLed::queued_two_phrases:
					state = "  <- queued, 2-phrase cycle";
					break;
				case SceneLed::other:
					break;
			}
			Serial_printf("  %2u %s%s\n", static_cast<unsigned>(section + 1), scene_name(section), state);
		}
	}

	// `phrases_text` is the rest of the line: empty for the next phrase, "2" for the 2-phrase cycle, and
	// "only" for the section without its clips
	inline bool execute(const char* argument, const char* phrases_text) {
		if (argument[0] == '\0') {
			print_status();
			return true;
		}
		if (strcmp(argument, "help") == 0) {
			print_help();
			return true;
		}
		if (strcmp(argument, "cancel") == 0) {
			scene_cancel();
			print_status();
			return true;
		}
		#ifdef SESSION_SCENE_CONTEXTS
			// the rest of the line is the scene's number, 1-10
			const int8_t section = static_cast<int8_t>(atoi(phrases_text) - 1);
			if (strcmp(argument, "info") == 0) {
				session_scene_print_info(section);
				return true;
			}
			if (
				strcmp(argument, "clear") == 0
				&& strcmp(phrases_text, "all") == 0
			) {
				for (uint8_t index = 0; index < scene_count(); ++index)
					session_scene_clear(static_cast<int8_t>(index));
				return true;
			}
			if (
				strcmp(argument, "store") == 0
				|| strcmp(argument, "clear") == 0
			) {
				if (!scene_valid(section)) {
					Serial_printf("No scene %s: use 1-%u\n", phrases_text, static_cast<unsigned>(scene_count()));
					return true;
				}
				if (strcmp(argument, "store") == 0)
					session_scene_store(section);
				else
					session_scene_clear(section);
				return true;
			}
		#endif

		const int number = atoi(argument);
		uint8_t phrases = 1;
		if (atoi(phrases_text) > 1)
			phrases = 2;
		const bool with_clips = strstr(phrases_text, "only") == nullptr;
		if (!scene_press(static_cast<int8_t>(number - 1), phrases, with_clips)) {
			Serial_printf("No scene %s: use 1-%u\n", argument, static_cast<unsigned>(scene_count()));
			return true;
		}
		print_status();
		return true;
	}
}

#endif
