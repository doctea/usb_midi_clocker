#include "Config.h"

#ifdef ENABLE_SESSION

// session_loop(): the Session's main-loop work, and the on-screen side of the lanes (what the knobs do,
// lock messages, the Session button's menu pages). Controllers only record presses; this does the
// drawing and the heavier work, outside their callbacks.

#include <stdio.h>
#include <string.h>

#include "session/session_lanes.h"
#include "session/session_clips.h"
#include "session/session_mutes.h"
#include "session/session_flash.h"
#include "session/session_scene_context.h"
#include "behaviours/behaviour_base.h"

#ifdef ENABLE_SCREEN
	#include "menu.h"
	#include "menu_flash.h"
	#include "session/menu_page_cycle.h"
	#ifdef ENABLE_PROGRESSION
		#include "session/session_scenes.h"
	#endif
#endif

#ifdef ENABLE_SCREEN
	// What the device knobs now do: the lane's heading with "1/3" on the right, then the page name over
	// the labels in two rows of four, laid out like the knobs, in large text if it fits.
	static void flash_lane_knob_page(uint8_t lane, uint8_t page_index, uint32_t update_key) {
		LaneKnobPage page;
		const uint8_t page_count = session_lanes.knob_page_count(lane);
		if (!session_lanes.get_knob_page(lane, page_index, page)) {
			const char* text = "no knob pages";
			if (session_lanes.behaviour(lane) == nullptr)
				text = "nothing on this lane";
			else if (page_count > 0)
				text = "no such knob page";
			flash_lane(lane, text, update_key);
			return;
		}

		char corner[8];
		snprintf(
			corner,
			sizeof(corner),
			"%u/%u",
			static_cast<unsigned>(page_index + 1),
			static_cast<unsigned>(page_count)
		);
		char text[MENU_FLASH_TEXT_MAX];
		const int name_length = snprintf(text, sizeof(text), "%s\n", page.name);
		if (
			name_length > 0
			&& name_length < static_cast<int>(sizeof(text))
		)
			lane_knob_page_layout(page, text + name_length, sizeof(text) - name_length);

		MenuFlashMessage message = lane_flash_message(lane, text, update_key, corner);
		// four 4-character labels a row fit a 240-pixel screen in large text; smaller if they don't
		message.max_text_size = 2;
		message_flash(message);
	}

	// Adds a menu page index to the list, unless it's invalid or already there (two patterns can share one
	// page).
	static void add_menu_page_index(int index, int* indexes, uint8_t& count, uint8_t capacity) {
		if (
			index < 0
			|| index >= menu->get_number_pages()
			|| count >= capacity
		)
			return;
		for (uint8_t i = 0; i < count; ++i) {
			if (indexes[i] == index)
				return;
		}
		indexes[count++] = index;
	}

	// The menu pages for a lane's knob page, as menu indexes: the ones the behaviour names, else the
	// behaviour's own page. Returns how many.
	static uint8_t lane_menu_page_indexes(uint8_t lane, uint8_t knob_page, int* indexes, uint8_t capacity) {
		DeviceBehaviourUltimateBase* behaviour = session_lanes.behaviour(lane);
		if (behaviour == nullptr)
			return 0;

		page_t* pages[DeviceBehaviourUltimateBase::max_lane_knob_menu_pages] = {};
		const uint8_t page_count = behaviour->get_lane_knob_menu_pages(
			knob_page,
			pages,
			DeviceBehaviourUltimateBase::max_lane_knob_menu_pages
		);
		uint8_t count = 0;
		for (uint8_t i = 0; i < page_count; ++i) {
			if (pages[i] != nullptr)
				add_menu_page_index(menu->get_index_for_page(pages[i]), indexes, count, capacity);
		}
		if (count == 0)
			add_menu_page_index(behaviour->routing_page_index, indexes, count, capacity);
		return count;
	}

	static MenuPageCycle menu_page_cycle;

	static void open_menu_page(int index) {
		if (
			index < 0
			|| index >= menu->get_number_pages()
		)
			return;
		menu->close_overlay();
		menu->open_page(index);
	}

	// Session button: the next of the selected lane's pages for its current knob page, then back.
	static void show_next_lane_menu_page(uint32_t update_key) {
		if (menu == nullptr)
			return;
		const uint8_t lane = session_lanes.selected();
		int indexes[DeviceBehaviourUltimateBase::max_lane_knob_menu_pages];
		const uint8_t count = lane_menu_page_indexes(
			lane,
			session_lanes.knob_page(),
			indexes,
			DeviceBehaviourUltimateBase::max_lane_knob_menu_pages
		);
		if (count == 0) {
			flash_lane(lane, "no menu page", update_key);
			return;
		}
		open_menu_page(menu_page_cycle.next(indexes, count, menu->get_selected_page_index()));
	}

	// Shift + Session: straight back to where the menu was before the cycle started.
	static void show_menu_page_before_cycle() {
		if (menu == nullptr)
			return;
		open_menu_page(menu_page_cycle.back(menu->get_selected_page_index()));
	}
#endif

void session_loop() {
	// storing and launching clips (pads only record what to do)
	session_clips.loop();
	// mute and solo: changes at the bar, and keeping the matrix's silenced connections up to date
	session_mutes.loop();
	#ifdef SESSION_SCENE_CONTEXTS
		// scenes' modulation: applied when a scene starts, stored and cleared on request
		session_scene_context_loop();
	#endif

	#ifdef ENABLE_SCREEN
		static constexpr uint32_t select_message_key = 0x4c414e45u;	// "LANE"
		static constexpr uint32_t lock_message_key = 0x4c4f434bu;	// "LOCK"
		static constexpr uint32_t menu_jump_message_key = 0x4a554d50u;	// "JUMP"
		static uint32_t reported_requests = 0;
		static uint32_t handled_menu_next = 0;
		static uint32_t handled_menu_back = 0;

		#ifdef ENABLE_PROGRESSION
			session_scenes_loop();
		#endif

		// the Session button is pressed in a controller callback; the page changes are done here
		const uint32_t menu_back = session_lanes.menu_page_back_requests();
		if (menu_back != handled_menu_back) {
			handled_menu_back = menu_back;
			show_menu_page_before_cycle();
		}
		const uint32_t menu_next = session_lanes.menu_page_next_requests();
		if (menu_next != handled_menu_next) {
			handled_menu_next = menu_next;
			show_next_lane_menu_page(menu_jump_message_key);
		}

		// selecting a lane or a knob page (even the same one again) shows what the knobs now do;
		// requests start at 0, so the default selection isn't announced at startup
		const uint32_t requests = session_lanes.knob_page_requests();
		if (requests != reported_requests) {
			reported_requests = requests;
			flash_lane_knob_page(session_lanes.selected(), session_lanes.knob_page(), select_message_key);
		}

		uint8_t locked_lane;
		if (session_lanes.lock_notice.take(locked_lane)) {
			flash_lane(
				locked_lane,
				lane_lock_name(session_lanes.lane_lock(locked_lane)),
				lock_message_key
			);
		}
	#endif
}

#endif
