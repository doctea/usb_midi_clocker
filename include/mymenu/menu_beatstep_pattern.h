#pragma once

// Shows the BeatStep's current pattern: one row of 16 steps, with each step's note underneath, and
// (with patch v6) where it is playing. Read-only. The pattern is whatever the patched firmware last
// reported (docs/beatstep-plan.md); the BeatStep owns it, and nothing here changes it.

#include "Config.h"

#if defined(ENABLE_SCREEN) && defined(ENABLE_BEATSTEP) && defined(ENABLE_BEATSTEP_SYSEX)

#include "menu.h"
#include "midi_helpers.h"
#include "behaviours/behaviour_beatstep.h"

class BeatstepPatternDisplay : public MenuItem {
	public:
		static const int NOTE_NAME_CHARACTERS = 3;	// e.g. "C#4"
		static const int CELL_GAP = 2;
		static const int CURSOR_HEIGHT = 3;			// the playhead bar under the steps
		static const int TITLE_LENGTH = 72;

		DeviceBehaviour_Beatstep *beatstep = nullptr;

		BeatstepPatternDisplay(const char *label, DeviceBehaviour_Beatstep *beatstep) : MenuItem(label, false) {
			this->beatstep = beatstep;
			IF_MENU_PERF_PARTIAL_UPDATES(this->add_redraw_policy(REDRAW_ON_CUSTOM);)
		}

		// the label, then what patch v6 reports: the loaded memory, and anything that stops the BeatStep playing along,
		// then (patch v10) whether a step size / length change is waiting. e.g. "Pattern: memory 5, stopped, internal clock"
		void make_title(char *title, size_t size) {
			char memory_text[16] = "";
			if (beatstep->loaded_memory > 0)
				snprintf(memory_text, sizeof(memory_text), ": memory %i", beatstep->loaded_memory);
			const char *stopped_text = (beatstep->transport_playing == 0) ? ", stopped" : "";
			const char *clock_text = (beatstep->sync_external == 0) ? ", internal clock" : "";
			const char *queued_text = beatstep->change_pending ? ", change queued" : "";

			snprintf(title, size, "%s%s%s%s%s", label, memory_text, stopped_text, clock_text, queued_text);
		}

		virtual int display(Coord pos, bool selected, bool opened) override {
			// stock firmware, or not connected yet: there is no pattern to show
			if (!beatstep->is_patched_firmware()) {
				pos.y = header(label, pos, selected, opened);
				tft->setCursor(pos.x, pos.y);
				tft->setTextSize(0);
				colours(false, GREY, BLACK);
				tft->printf("No pattern: %s\n", beatstep->get_link_status());
				return tft->getCursorY();
			}

			char title[TITLE_LENGTH];
			make_title(title, sizeof(title));
			pos.y = header(title, pos, selected, opened);
			tft->setCursor(pos.x, pos.y);
			tft->setTextSize(0);

			const int cell_width = tft->width() / BEATSTEP_NUM_STEPS;
			const int cell_height = cell_width / 2;
			const int cursor_y = pos.y + cell_height + 1;
			const int note_y = cursor_y + CURSOR_HEIGHT + CELL_GAP;

			// leave the octave off if the full name wouldn't fit under its step
			const bool show_octave = (NOTE_NAME_CHARACTERS * tft->currentCharacterWidth()) <= cell_width;

			// both are -1 when stopped, or with firmware before patch v6
			const int8_t playhead = beatstep->get_playhead();
			const int8_t playing_step = beatstep->get_playing_step();

			// the playhead counts time from the window start (patch v9; 0 before), so draw it from there
			int8_t playhead_cell = -1;
			if (playhead >= 0)
				playhead_cell = (playhead + beatstep->get_window_start()) % BEATSTEP_NUM_STEPS;

			for (uint8_t step = 0; step < BEATSTEP_NUM_STEPS; step++) {
				const int x = pos.x + (step * cell_width);
				const bool step_is_on = beatstep->get_step_on(step) > 0;
				const bool in_pattern = beatstep->is_step_in_window(step);

				// steps outside the window (the pattern length, from the window start) are shown dimmed
				uint16_t outline_colour = GREY;
				uint16_t fill_colour = BLACK;
				uint16_t note_colour = GREY;
				if (step_is_on && in_pattern) {
					outline_colour = GREEN;
					fill_colour = GREEN;
					note_colour = C_WHITE;
				} else if (step_is_on) {
					fill_colour = GREY;
				} else if (!in_pattern) {
					outline_colour = tft->halfbright_565(GREY);
				}

				// the step that is sounding: white if it is on, a white outline if it is off
				if (step == playing_step) {
					outline_colour = C_WHITE;
					if (step_is_on)
						fill_colour = C_WHITE;
				}

				tft->fillRect(x, pos.y, cell_width - CELL_GAP, cell_height, fill_colour);
				tft->drawRect(x, pos.y, cell_width - CELL_GAP, cell_height, outline_colour);

				// the playhead bar: where the BeatStep is in the pattern, in time. playing forwards, that is
				// the sounding step; in the other directions it isn't. with patch v8 the sounding step is
				// reported and lit above; before v8 only the bar is shown in the other directions
				uint16_t cursor_colour = BLACK;
				if (step == playhead_cell)
					cursor_colour = C_WHITE;
				tft->fillRect(x, cursor_y, cell_width - CELL_GAP, CURSOR_HEIGHT, cursor_colour);

				// padded, so a shorter name overwrites a longer one
				colours(false, note_colour, BLACK);
				tft->setCursor(x, note_y);
				tft->printf("%-*s", NOTE_NAME_CHARACTERS, get_note_name_c(beatstep->get_step_note(step), 1, show_octave));
			}

			pos.y = note_y + tft->getRowHeight() + CELL_GAP;
			tft->setCursor(pos.x, pos.y);
			return pos.y;
		}

		#if MENU_PERF_PARTIAL_UPDATES
			uint32_t drawn_state_changes = 0;
			uint8_t drawn_link_state = 0xFF;

			virtual bool check_needs_redraw_custom(bool selected, bool opened) override {
				if (
					beatstep->state_changes == drawn_state_changes
					&& beatstep->link_state == drawn_link_state
				)
					return false;

				drawn_state_changes = beatstep->state_changes;
				drawn_link_state = beatstep->link_state;
				return true;
			}
		#endif
};

#endif
