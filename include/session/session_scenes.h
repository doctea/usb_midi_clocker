#pragma once

// Scenes: Scene Launch N queues song section N, which starts when the current phrase ends, or, with
// a long press, at the end of the current 2-phrase cycle. With Session clips, every lane with a clip
// in row N launches it as the section starts; Shift + Scene Launch queues the section only.
// The APC40, the Progression menu and the `scene` console command all go through these, so they
// always agree. Controllers only translate presses into these calls and draw scene_led().

#include "Config.h"

#ifdef ENABLE_PROGRESSION

#include <stdint.h>
#include <stdio.h>
#include "arranger.h"
#include "bpm.h"
#include "session/launch_button.h"
#ifdef ENABLE_SESSION
	#include "session/session_clips.h"
#endif
#ifdef ENABLE_SCREEN
	#include "menu_flash.h"

	// Every message about scenes looks the same: headed "Scenes", in white. A newer message with the
	// same key replaces it; wide boxes fit more, e.g. a row of section names.
	inline void flash_scenes(const char* text, uint32_t update_key, bool wide = false) {
		MenuFlashMessage message("Scenes", text, DEFAULT_FLASH_MESSAGE_MS, C_WHITE);
		message.update_key = update_key;
		message.wide = wide;
		message_flash(message);
	}
#endif

// What a Scene Launch light shows.
enum class SceneLed : uint8_t {
	other,				// a section that is neither playing nor queued
	current,			// playing now
	queued,				// starts at the end of the phrase
	queued_two_phrases	// starts at the end of the 2-phrase cycle
};

inline SceneLed scene_led_for(int8_t section, int8_t current, int8_t queued, uint8_t queued_phrases) {
	if (section == queued) {
		if (queued_phrases > 1)
			return SceneLed::queued_two_phrases;
		return SceneLed::queued;
	}
	if (section == current)
		return SceneLed::current;
	return SceneLed::other;
}

inline uint8_t scene_count() {
	return NUM_SONG_SECTIONS;
}

inline bool scene_valid(int8_t section) {
	return section >= 0 && section < NUM_SONG_SECTIONS;
}

// The section playing now, or -1 without an arranger.
inline int8_t scene_current() {
	if (arranger == nullptr)
		return -1;
	return arranger->current_section;
}

// The section queued to start, or -1.
inline int8_t scene_queued() {
	if (arranger == nullptr)
		return -1;
	return arranger->pending_phrase_section;
}

// How many phrases the queued section waits for: 1 = the end of this phrase, 2 = the end of the
// 2-phrase cycle.
inline uint8_t scene_queued_phrases() {
	if (arranger == nullptr)
		return 1;
	return arranger->pending_phrase_cycle;
}

inline bool scene_queue(int8_t section, uint8_t phrases = 1) {
	if (
		arranger == nullptr
		|| !scene_valid(section)
	)
		return false;
	return arranger->queue_phrase_section(section, phrases);
}

inline void scene_cancel() {
	if (arranger == nullptr)
		return;
	arranger->cancel_phrase_section();
	#ifdef ENABLE_SESSION
		session_clips.cancel_row();
	#endif
}

// Queue the section, and with_clips, that row's clips to launch with it.
inline bool scene_launch(int8_t section, uint8_t phrases, bool with_clips) {
	if (!scene_queue(section, phrases))
		return false;
	#ifdef ENABLE_SESSION
		if (with_clips)
			session_clips.launch_row(section);
		else
			session_clips.cancel_row();
	#else
		(void)with_clips;
	#endif
	return true;
}

// A short Scene Launch press, all at once: queue the section, or cancel it if it's already queued.
inline bool scene_press(int8_t section, uint8_t phrases = 1, bool with_clips = true) {
	if (
		arranger == nullptr
		|| !scene_valid(section)
	)
		return false;
	if (scene_queued() == section) {
		scene_cancel();
		return true;
	}
	return scene_launch(section, phrases, with_clips);
}

// Does what a Scene Launch button's LaunchButton (session/launch_button.h) says, for that button's
// section: "launch" = at the next phrase, "later" = at the end of the 2-phrase cycle.
inline void scene_apply(LaunchAction action, int8_t section, bool with_clips = true) {
	switch (action) {
		case LaunchAction::launch:
			scene_launch(section, 1, with_clips);
			return;
		case LaunchAction::launch_later:
			scene_launch(section, 2, with_clips);
			return;
		case LaunchAction::cancel:
			if (scene_queued() == section)
				scene_cancel();
			return;
		case LaunchAction::none:
			return;
	}
}

// Does the queued section start on the next bar? on_phrase: the next bar starts a phrase (from
// session/bar_due.h). The same test as Arranger::on_phrase(), one tick early, so clips can launch
// in time for the section's first tick.
inline bool scene_starts_next_bar(bool on_phrase) {
	if (
		!on_phrase
		|| !playing
		|| arranger == nullptr
		|| !arranger->enabled
		|| !scene_valid(scene_queued())
	)
		return false;
	const uint8_t cycle = scene_queued_phrases();
	if (cycle <= 1)
		return true;
	const uint32_t next_phrase = (ticks + 1) / PPQN / BEATS_PER_BAR / BARS_PER_PHRASE;
	return next_phrase % cycle == 0;
}

// Has a section just started (within its first bar)? For when the main loop missed the tick before.
inline bool scene_just_started(int8_t section) {
	return playing
		&& scene_current() == section
		&& BPM_PHASE_TICKS(ticks) % TICKS_PER_PHRASE < TICKS_PER_BAR;
}

inline SceneLed scene_led(int8_t section) {
	return scene_led_for(section, scene_current(), scene_queued(), scene_queued_phrases());
}

inline const char* scene_name(int8_t section) {
	if (!scene_valid(section))
		return "none";
	return get_section_name(section);
}

#ifdef ENABLE_SCREEN
	// Call from the main loop: flashes "Chorus 1 queued", "... queued, 2-phrase cycle", "... cancelled"
	// or "... playing" when the queue changes, however it was changed (Scene Launch, menu or console).
	inline void session_scenes_loop() {
		static constexpr uint32_t queue_message_key = 0x5343454eu;	// "SCEN"
		static bool started = false;
		static int8_t announced = -1;
		static uint8_t announced_phrases = 1;

		const int8_t queued = scene_queued();
		const uint8_t phrases = scene_queued_phrases();
		if (!started) {
			// not announced at startup
			started = true;
			announced = queued;
			announced_phrases = phrases;
			return;
		}
		if (
			queued == announced
			&& phrases == announced_phrases
		)
			return;
		const int8_t previous = announced;
		announced = queued;
		announced_phrases = phrases;

		char text[MENU_FLASH_TEXT_MAX];
		if (scene_valid(queued)) {
			if (phrases > 1)
				snprintf(text, sizeof(text), "%s queued, %u-phrase cycle", scene_name(queued), static_cast<unsigned>(phrases));
			else
				snprintf(text, sizeof(text), "%s queued", scene_name(queued));
		} else if (previous == scene_current()) {
			snprintf(text, sizeof(text), "%s playing", scene_name(previous));
		} else {
			snprintf(text, sizeof(text), "%s cancelled", scene_name(previous));
		}

		flash_scenes(text, queue_message_key);
	}
#endif

#endif
