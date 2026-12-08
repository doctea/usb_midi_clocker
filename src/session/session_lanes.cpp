#include "Config.h"
#include "ConfigMidi.h"		// defines ENABLE_NEUTRON etc.

#ifdef ENABLE_SESSION

#include "session/session_lanes.h"

#include <stdio.h>
#include <string.h>

#include "behaviours/behaviour_base.h"
#ifdef ENABLE_EUCLIDIAN
	#include "behaviours/behaviour_euclidianrhythms.h"
#endif
#ifdef ENABLE_FLEXIARP
	#include "behaviours/behaviour_flexiarp.h"
#endif
#ifdef ENABLE_TURINGMACHINE
	#include "behaviours/behaviour_turingmachine.h"
#endif
#ifdef ENABLE_PROGRESSION
	#include "behaviours/behaviour_progression.h"
#endif
#ifdef ENABLE_SKULPTSYNTH
	#include "behaviours/behaviour_skulptsynth.h"
#endif
#ifdef ENABLE_NEUTRON
	#include "behaviours/behaviour_neutron.h"
#endif

#ifdef ENABLE_SCREEN
	#include "menu.h"
	#include "menu_flash.h"
	#include "session/menu_page_cycle.h"
	#ifdef ENABLE_PROGRESSION
		#include "session/session_scenes.h"
	#endif
#endif

SessionLanes session_lanes;

SessionLanes::SessionLanes() {
	this->set_path_segment("session");
	for (uint8_t lane = 0; lane < lane_count; ++lane)
		lanes[lane] = no_candidate;
}

// The behaviours are created during setup, so the list is filled in on first use rather than at construction.
void SessionLanes::build_candidates() {
	if (candidates_found > 0)
		return;

	auto add = [this](DeviceBehaviourUltimateBase* behaviour, LaneRole role) {
		if (behaviour == nullptr || candidates_found >= max_candidates)
			return;
		candidates[candidates_found].behaviour = behaviour;
		candidates[candidates_found].role = role;
		++candidates_found;
	};

	#ifdef ENABLE_EUCLIDIAN
		add(behaviour_euclidianrhythms, LaneRole::Generator);
	#endif
	#ifdef ENABLE_FLEXIARP
		add(behaviour_flexiarp, LaneRole::Generator);
	#endif
	#ifdef ENABLE_TURINGMACHINE
		add(behaviour_turingmachine, LaneRole::Generator);
	#endif
	#ifdef ENABLE_PROGRESSION
		add(behaviour_progression, LaneRole::Generator);
	#endif
	#ifdef ENABLE_SKULPTSYNTH
		add(behaviour_skulptsynth, LaneRole::Destination);
	#endif
	#ifdef ENABLE_NEUTRON
		add(behaviour_neutron, LaneRole::Destination);
	#endif
}

uint8_t SessionLanes::candidate_count() {
	build_candidates();
	return candidates_found;
}

const LaneCandidate* SessionLanes::candidate(uint8_t index) {
	build_candidates();
	if (index >= candidates_found)
		return nullptr;
	return &candidates[index];
}

int8_t SessionLanes::find_candidate(const char* label) {
	if (label == nullptr || label[0] == '\0')
		return no_candidate;
	build_candidates();
	for (uint8_t index = 0; index < candidates_found; ++index) {
		if (strcmp(candidates[index].behaviour->get_label(), label) == 0)
			return static_cast<int8_t>(index);
	}
	return no_candidate;
}

bool SessionLanes::assign(uint8_t lane, int8_t candidate_index) {
	if (lane >= lane_count)
		return false;
	if (candidate_index != no_candidate && candidate(static_cast<uint8_t>(candidate_index)) == nullptr)
		return false;
	if (lanes[lane] == candidate_index)
		return true;

	// a behaviour can only be on one lane, so take it off any other lane first
	if (candidate_index != no_candidate) {
		for (uint8_t other = 0; other < lane_count; ++other) {
			if (lanes[other] == candidate_index)
				lanes[other] = no_candidate;
		}
	}
	lanes[lane] = candidate_index;
	++change_revision;
	return true;
}

int8_t SessionLanes::assigned_candidate(uint8_t lane) const {
	if (lane >= lane_count)
		return no_candidate;
	return lanes[lane];
}

DeviceBehaviourUltimateBase* SessionLanes::behaviour(uint8_t lane) {
	if (lane >= lane_count || lanes[lane] == no_candidate)
		return nullptr;
	const LaneCandidate* assigned = candidate(static_cast<uint8_t>(lanes[lane]));
	if (assigned == nullptr)
		return nullptr;
	return assigned->behaviour;
}

const char* SessionLanes::lane_label(uint8_t lane) {
	DeviceBehaviourUltimateBase* assigned = behaviour(lane);
	if (assigned == nullptr)
		return "";
	return assigned->get_label();
}

#ifdef ENABLE_SCREEN
	uint16_t SessionLanes::lane_colour(uint8_t lane, uint16_t empty_colour) {
		DeviceBehaviourUltimateBase* assigned = behaviour(lane);
		if (assigned == nullptr)
			return empty_colour;
		return assigned->colour;
	}
#endif

// Cheap enough to call from a controller callback; feedback is shown later by session_loop().
bool SessionLanes::select(uint8_t lane) {
	if (lane >= lane_count)
		return false;
	if (lane != selected_lane) {
		selected_lane = lane;
		++change_revision;
	}
	++knob_page_request_count;
	return true;
}

bool SessionLanes::select_knob_page(uint8_t page) {
	if (page >= LaneKnobPage::max_pages)
		return false;
	const uint8_t lane = selected_lane;
	if (page != lane_knob_pages[lane]) {
		lane_knob_pages[lane] = page;
		++change_revision;
	}
	++knob_page_request_count;
	return true;
}

uint8_t SessionLanes::knob_page(uint8_t lane) const {
	if (lane >= lane_count)
		return 0;
	return lane_knob_pages[lane];
}

uint8_t SessionLanes::knob_page_count(uint8_t lane) {
	DeviceBehaviourUltimateBase* assigned = behaviour(lane);
	if (assigned == nullptr)
		return 0;
	return assigned->get_lane_knob_page_count();
}

bool SessionLanes::get_knob_page(uint8_t lane, uint8_t page_index, LaneKnobPage& page) {
	DeviceBehaviourUltimateBase* assigned = behaviour(lane);
	if (assigned == nullptr)
		return false;
	return assigned->get_lane_knob_page(page_index, page);
}

const char* SessionLanes::knob_held_reason(LaneLock lock, const LaneKnob& knob) {
	if (
		knob.frozen_with_lane
		&& lock == LaneLock::Frozen
	)
		return "frozen";
	if (knob.hold_source != nullptr)
		return knob.hold_source->knob_held_reason();
	return nullptr;
}

bool SessionLanes::lane_lock_supported(uint8_t lane) {
	DeviceBehaviourUltimateBase* assigned = behaviour(lane);
	return assigned != nullptr && assigned->supports_lane_lock();
}

bool SessionLanes::lane_lock_without_freeze_supported(uint8_t lane) {
	DeviceBehaviourUltimateBase* assigned = behaviour(lane);
	return assigned != nullptr && assigned->supports_lane_lock_without_freeze();
}

LaneLock SessionLanes::lane_lock(uint8_t lane) {
	if (!lane_lock_supported(lane))
		return LaneLock::Unlocked;
	return behaviour(lane)->get_lane_lock();
}

// Cheap (sets the patterns' lock flags), so it is safe from a controller callback.
bool SessionLanes::set_lane_lock(uint8_t lane, LaneLock lock) {
	if (!lane_lock_supported(lane))
		return false;
	if (lock == LaneLock::Locked && !lane_lock_without_freeze_supported(lane))
		lock = LaneLock::Frozen;
	behaviour(lane)->set_lane_lock(lock);
	lock_feedback_lane = lane;
	return true;
}

bool SessionLanes::press_lane_lock(uint8_t lane, bool shifted) {
	if (!lane_lock_supported(lane))
		return false;
	LaneLock wanted = LaneLock::Locked;
	if (
		shifted
		|| !lane_lock_without_freeze_supported(lane)
	)
		wanted = LaneLock::Frozen;
	if (lane_lock(lane) == wanted)
		return set_lane_lock(lane, LaneLock::Unlocked);
	return set_lane_lock(lane, wanted);
}

bool SessionLanes::lock_button_pressed(uint8_t lane, bool shifted) {
	if (!lane_lock_supported(lane))
		return false;
	LaneLock result;
	const bool change = lock_buttons[lane].pressed(
		lane_lock(lane),
		shifted,
		lane_lock_without_freeze_supported(lane),
		result
	);
	if (!change)
		return false;
	return set_lane_lock(lane, result);
}

bool SessionLanes::lock_button_held(uint8_t lane) {
	if (lane >= lane_count)
		return false;
	LaneLock result;
	if (!lock_buttons[lane].held(result))
		return false;
	return set_lane_lock(lane, result);
}

bool SessionLanes::lock_button_released(uint8_t lane, bool was_held) {
	if (lane >= lane_count)
		return false;
	LaneLock result;
	if (!lock_buttons[lane].released(was_held, result))
		return false;
	return set_lane_lock(lane, result);
}

// Assignments are saved by behaviour label, e.g. "lane_1=Euclidian Rhythms", so they survive code changes.
void SessionLanes::setup_saveable_settings() {
	for (uint8_t lane = 0; lane < lane_count; ++lane) {
		snprintf(setting_labels[lane], sizeof(setting_labels[lane]), "lane_%u", static_cast<unsigned>(lane + 1));
		register_setting(
			new LSaveableSetting<const char*>(
				setting_labels[lane],
				"Session",
				nullptr,
				[this, lane](const char* label) { this->assign(lane, this->find_candidate(label)); },
				[this, lane]() -> const char* { return this->lane_label(lane); }
			),
			SL_SCOPE_PROJECT
		);
	}
}

#ifdef ENABLE_SCREEN
	// e.g. "Lane 3: Euclidian Rhythms", in the behaviour's colour; a newer message with the same key replaces it.
	static void flash_lane_message(uint8_t lane, const char* text, uint32_t update_key) {
		char source[MENU_FLASH_SOURCE_MAX];
		snprintf(source, sizeof(source), "Lane %u", static_cast<unsigned>(lane + 1));
		MenuFlashMessage message(source, text, DEFAULT_FLASH_MESSAGE_MS, session_lanes.lane_colour(lane, C_WHITE));
		message.update_key = update_key;
		message_flash(message);
	}

	// What the device knobs now do: headed "Lane 1: Euclidian Rhythms", then the page in large text,
	// e.g. "Groups (1/8)", over the labels in two rows of four, laid out like the knobs. Lanes without
	// knob pages just name their behaviour.
	static void flash_lane_knob_page(uint8_t lane, uint8_t page_index, uint32_t update_key) {
		LaneKnobPage page;
		const uint8_t page_count = session_lanes.knob_page_count(lane);
		if (!session_lanes.get_knob_page(lane, page_index, page)) {
			const char* label = session_lanes.lane_label(lane);
			char text[MENU_FLASH_TEXT_MAX];
			if (label[0] == '\0')
				snprintf(text, sizeof(text), "(empty)");
			else if (page_count > 0)
				snprintf(text, sizeof(text), "%s: no knob page %u", label, static_cast<unsigned>(page_index + 1));
			else
				snprintf(text, sizeof(text), "%s", label);
			flash_lane_message(lane, text, update_key);
			return;
		}

		char source[MENU_FLASH_SOURCE_MAX];
		const int source_length = snprintf(
			source,
			sizeof(source),
			"Lane %u: %s",
			static_cast<unsigned>(lane + 1),
			session_lanes.lane_label(lane)
		);
		// a long behaviour name: drop "Lane " rather than the end of the name
		if (source_length >= static_cast<int>(sizeof(source)))
			snprintf(source, sizeof(source), "%u: %s", static_cast<unsigned>(lane + 1), session_lanes.lane_label(lane));

		char text[MENU_FLASH_TEXT_MAX];
		const int title_length = snprintf(
			text,
			sizeof(text),
			"%s (%u/%u)\n",
			page.name,
			static_cast<unsigned>(page_index + 1),
			static_cast<unsigned>(page_count)
		);
		if (
			title_length > 0
			&& title_length < static_cast<int>(sizeof(text))
		)
			lane_knob_page_layout(page, text + title_length, sizeof(text) - title_length);

		MenuFlashMessage message(source, text, DEFAULT_FLASH_MESSAGE_MS, session_lanes.lane_colour(lane, C_WHITE));
		message.update_key = update_key;
		// all three lines in large text, in a box as wide as the screen allows, so four 4-character
		// labels fit a 240-pixel screen; the flash drops to a smaller size if they still don't
		message.max_text_size = 2;
		message.wide = true;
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
			const char* label = session_lanes.lane_label(lane);
			if (label[0] == '\0')
				label = "(empty)";
			char text[MENU_FLASH_TEXT_MAX];
			snprintf(text, sizeof(text), "%s: no menu page", label);
			flash_lane_message(lane, text, update_key);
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

		const uint8_t locked_lane = session_lanes.lock_feedback_lane;
		if (locked_lane != SessionLanes::no_lane) {
			session_lanes.lock_feedback_lane = SessionLanes::no_lane;
			char text[MENU_FLASH_TEXT_MAX];
			const char* state = "unlocked";
			const LaneLock lock = session_lanes.lane_lock(locked_lane);
			if (lock == LaneLock::Frozen)
				state = "frozen";
			else if (lock == LaneLock::Locked)
				state = "locked";
			snprintf(text, sizeof(text), "%s %s", session_lanes.lane_label(locked_lane), state);
			flash_lane_message(locked_lane, text, lock_message_key);
		}
	#endif
}

#endif
