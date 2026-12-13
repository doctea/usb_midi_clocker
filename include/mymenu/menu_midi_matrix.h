#pragma once

#include "Config.h"
#include "midi/midi_outs.h"
#include "midi/midi_out_wrapper.h"
#include "midi/midi_mapper_matrix_manager.h"
#include "midi/midi_routing_model.h"
#include "mymenu/menu_midioutputwrapper.h"
#include "mymenu/menuitems_notedisplay.h"

#include "menuitems.h"

void setup_menu_midi();

class MidiMatrixSelectorControl : /*virtual*/ public SelectorControl<int> {

    // Repeat the populated palette; sizing it to MAX_NUM_TARGETS adds black entries.
    // https://ankiewicz.com/color/hex/00cccc <- colour palette picker
    const uint16_t target_colours[30] = {
        0xF800,        //#define ST77XX_RED        
        0xDCDD,        //#define ST77XX_GREEN      
        0x0679,        //#define ST77XX_BLUE       
        0x07FF,        //#define ST77XX_CYAN       
        0xF81F,        //#define ST77XX_MAGENTA   
        0xFFE0,        //#define ST77XX_YELLOW     
        0xFC00,        //#define ST77XX_ORANGE     
        0xF710,        //#define ST77XX_PINK       250 + 250 + 
        (0xF800 + 0x001F)/2,
        (0x07E0 + 0x07FF)/2,
        (0xF81F + 0xFC00)/2,
        (0xFA1F + 0xF800)/2,
        (0x07E0 + 0x001F)/2,
        (0xF800 + 0x07FF)/2,
        (0xF81F + 0xFC00)/2,
        (0xA81F + 0xF877)/2,
        (0x07E0 + 0xFC00)/2,
        (0xF710 + 0xFC00)/2,
        (0xF710 + 0xF877)/2,
        (0xF800 + 0xFC00)/2,
        (0x07E0 + 0x001F)/2,
        (0xF81F + 0xFC00)/3,
        250 + (0x07E0 + 0x001F)/3,
        250 + (0xF800 + 0x07FF)/3,
        0xCE60,     // yellowy
        0xCF1D,     // bluey
        0xA578,     // grey-blue
        0x9E66,     // yellow-green
        0xA670,     // nicey green
        0x8351,     // purprey
    }; 

    uint16_t get_colour_for_target_id(target_id_t target_id) {
        if (target_id < 0) return C_WHITE;
        return target_colours[target_id % (sizeof(target_colours)/sizeof(target_colours[0]))];
    }

    // Context panel rows (inline controls to avoid menu-diving)
    enum class PopupRow : uint8_t {
        CONNECT_TOGGLE = 0,
        PAUSE_TOGGLE,
        CHANNEL,
        QUANTISE_MODE,
        JUMP_SOURCE,
        JUMP_TARGET,
        PAUSE_ALL_FROM_SOURCE,
        RESUME_ALL_FROM_SOURCE,
        PAUSE_ALL_TO_TARGET,
        RESUME_ALL_TO_TARGET,
        DISCONNECT_OTHER_SOURCES_TO_TARGET,
        DISCONNECT_OTHER_TARGETS_FROM_SOURCE,
		HISTORY_FREEZE,
		HISTORY_CLEAR,
        _COUNT
    };

    enum class Mode : uint8_t {
        SOURCE_SELECT = 0,
        TARGET_SELECT,
        CONTEXT_PANEL,
    };
    Mode mode = Mode::SOURCE_SELECT;

    // Separate index variables per side so switching modes doesn't cause jumps
    int selected_source_value_index = 0;  // cursor within the source list
    int selected_target_value_index = 0;  // cursor within the target list
    int selected_context_index = 0;       // cursor within context panel

    // These are set when we enter TARGET_SELECT / CONTEXT_PANEL
    source_id_t sel_source = -1;
    target_id_t sel_target = -1;
    Mode context_return_mode = Mode::TARGET_SELECT;  // which list the context panel was opened from

    char ctx_scratch[40];
	MIDIConnectionMonitor connection_monitor;
	MIDIConnectionMonitor::HistorySnapshot history_status;
	MIDIConnectionNoteState::entry_t connection_held[MIDI_CONNECTION_NOTE_CAPACITY];
	NoteTracker connection_notes;
	NoteDisplay connection_note_display;
	#ifdef ENABLE_SCALES
		quantise_mode_t connection_quantise_mode = QUANTISE_MODE_NONE;
		NoteHarmonyDisplay connection_keyboard;
	#endif
	MIDIOutputWrapperDebugMenuItem connection_debug_display;

	void start_connection_monitor() {
		if (
			sel_source < 0
			|| sel_target < 0
			|| sel_source >= midi_matrix_manager->sources_count
			|| sel_target >= midi_matrix_manager->targets_count
		) {
			return;
		}
		connection_monitor.open(sel_source, sel_target);
		midi_matrix_manager->connection_monitor = &connection_monitor;
	}

	void stop_connection_monitor() {
		connection_monitor.close();
		if (midi_matrix_manager->connection_monitor == &connection_monitor)
			midi_matrix_manager->connection_monitor = nullptr;
	}

    int wrap_index(int idx, int count) const {
        if (count <= 0) return 0;
        while (idx < 0) idx += count;
        while (idx >= count) idx -= count;
        return idx;
    }

    MIDIRoutingModel routing() const { return MIDIRoutingModel(*midi_matrix_manager); }

	// list cursors are positions in the alphabetical order; these turn them into ids
	source_id_t source_id_at(int position) const {
		return midi_matrix_manager->get_source_id_at_sorted_position(position);
	}
	target_id_t target_id_at(int position) const {
		return midi_matrix_manager->get_target_id_at_sorted_position(position);
	}

    bool popup_row_enabled(PopupRow row) const {
        switch (row) {
            case PopupRow::CONNECT_TOGGLE:
                return sel_source >= 0 && sel_target >= 0;
            case PopupRow::PAUSE_TOGGLE:
            case PopupRow::CHANNEL:
            case PopupRow::QUANTISE_MODE:
                return sel_source >= 0 && sel_target >= 0 && routing().is_connected(sel_source, sel_target);
            case PopupRow::JUMP_SOURCE:
                return sel_source >= 0 && routing().source_page(sel_source) >= 0;
            case PopupRow::JUMP_TARGET:
                return sel_target >= 0 && routing().target_page(sel_target) >= 0;
            case PopupRow::PAUSE_ALL_FROM_SOURCE:
                return sel_source >= 0 && routing().summarise_from_source(sel_source).can_pause_all();
            case PopupRow::RESUME_ALL_FROM_SOURCE:
                return sel_source >= 0 && routing().summarise_from_source(sel_source).can_resume_all();
            case PopupRow::PAUSE_ALL_TO_TARGET:
                return sel_target >= 0 && routing().summarise_to_target(sel_target).can_pause_all();
            case PopupRow::RESUME_ALL_TO_TARGET:
                return sel_target >= 0 && routing().summarise_to_target(sel_target).can_resume_all();
            case PopupRow::DISCONNECT_OTHER_SOURCES_TO_TARGET:
                return sel_target >= 0 && midi_matrix_manager->connected_to_target_count(sel_target) > 1;
            case PopupRow::DISCONNECT_OTHER_TARGETS_FROM_SOURCE:
                // with no target selected, every connection from the source is "other"
                return sel_source >= 0 && midi_matrix_manager->connected_to_source_count(sel_source) > (sel_target >= 0 ? 1 : 0);
			case PopupRow::HISTORY_FREEZE:
			case PopupRow::HISTORY_CLEAR:
				return sel_source >= 0 && sel_target >= 0;
            default:
                return false;
        }
    }

    const char *popup_row_label(PopupRow row) {
        const bool conn = (sel_source >= 0 && sel_target >= 0) ? midi_matrix_manager->is_connected(sel_source, sel_target) : false;
        const auto *pol = midi_matrix_manager->get_connection_policy(sel_source, sel_target);
        switch (row) {
            case PopupRow::CONNECT_TOGGLE:
                return conn ? "Connected: yes" : "Connected: no";
            case PopupRow::PAUSE_TOGGLE:
                return pol ? (pol->paused ? "Paused: yes" : "Paused: no") : "Paused: --";
            case PopupRow::QUANTISE_MODE:
                if (pol) {
                    snprintf(ctx_scratch, sizeof(ctx_scratch), "Quantise: %s", MIDIRoutingModel::quantise_mode_label(pol->quantise_mode));
                    return ctx_scratch;
                }
                return "Quantise: --";
            case PopupRow::PAUSE_ALL_FROM_SOURCE:
            case PopupRow::RESUME_ALL_FROM_SOURCE:
            case PopupRow::PAUSE_ALL_TO_TARGET:
            case PopupRow::RESUME_ALL_TO_TARGET: {
                const bool from_source = row == PopupRow::PAUSE_ALL_FROM_SOURCE || row == PopupRow::RESUME_ALL_FROM_SOURCE;
                const bool pause = row == PopupRow::PAUSE_ALL_FROM_SOURCE || row == PopupRow::PAUSE_ALL_TO_TARGET;
                if ((from_source ? sel_source : sel_target) < 0)
                    return pause ? (from_source ? "Pause all from source" : "Pause all to target")
                                 : (from_source ? "Resume all from source" : "Resume all to target");
                const MIDIRouteSummary summary = from_source ? routing().summarise_from_source(sel_source)
                                                             : routing().summarise_to_target(sel_target);
                snprintf(ctx_scratch, sizeof(ctx_scratch), "%s all %s (%u)",
                    pause ? "Pause" : "Resume", from_source ? "from source" : "to target",
                    (unsigned int)(pause ? summary.live() : summary.paused));
                return ctx_scratch;
            }
            case PopupRow::CHANNEL:
                if (pol) {
                    if (pol->fixed_channel > 0)
                        snprintf(ctx_scratch, sizeof(ctx_scratch), "Channel: %2u", pol->fixed_channel);
                    else
                        snprintf(ctx_scratch, sizeof(ctx_scratch), "Channel: --");
                    return ctx_scratch;
                }
                return "Channel: --";
            case PopupRow::JUMP_SOURCE:
                return "Jump to source page";
            case PopupRow::JUMP_TARGET:
                return "Jump to target page";
            case PopupRow::DISCONNECT_OTHER_SOURCES_TO_TARGET:
                return "Disconnect other sources->target";
            case PopupRow::DISCONNECT_OTHER_TARGETS_FROM_SOURCE:
                return sel_target >= 0 ? "Disconnect other targets<-source" : "Disconnect all targets<-source";
			case PopupRow::HISTORY_FREEZE:
				connection_monitor.copy_history(history_status);
				return history_status.frozen ? "History: frozen" : "History: live";
			case PopupRow::HISTORY_CLEAR:
				return "Clear note history";
            default:
                return "";
        }
    }

    void popup_disconnect_others_to_target() {
        if (sel_target < 0) return;
        routing().disconnect_others_to_target(sel_target, sel_source);
    }

    void popup_disconnect_others_from_source() {
        if (sel_source < 0) return;
        routing().disconnect_others_from_source(sel_source, sel_target);
    }

    void popup_set_paused_bulk(bool from_source, bool paused) {
        const uint8_t changed = from_source ? routing().set_paused_from_source(sel_source, paused)
                                            : routing().set_paused_to_target(sel_target, paused);
        char msg[MENU_MESSAGE_MAX];
        snprintf(msg, MENU_MESSAGE_MAX, "%s %u route%s", paused ? "Paused" : "Resumed",
            (unsigned int)changed, changed == 1 ? "" : "s");
        menu_set_last_message(msg, GREEN);
    }

    void enter_context_panel() {
        context_return_mode = mode;
        selected_context_index = 0;
        selected_value_index = 0;
        mode = Mode::CONTEXT_PANEL;
		start_connection_monitor();
    }

    void toggle_connection_with_feedback(source_id_t source, target_id_t target) {
        bool connected = false;
        if (routing().is_connected(source, target)) {
            routing().disconnect(source, target);
        } else {
            const MIDIRouteConnectResult result = routing().connect(source, target);
            if (result != MIDIRouteConnectResult::CONNECTED && result != MIDIRouteConnectResult::ALREADY_CONNECTED) {
                menu_set_last_message(MIDIRoutingModel::connect_result_message(result), RED);
                return;
            }
            connected = true;
        }
        char msg[MENU_MESSAGE_MAX];
        snprintf(msg, MENU_MESSAGE_MAX, connected ? "%-5.18s <-> %-5.18s" : "%-5.18s </> %-5.18s",
            midi_matrix_manager->get_label_for_source_id(source),
            midi_matrix_manager->get_label_for_target_id(target));
        menu_set_last_message(msg, GREEN);
    }

    // Returns true when button_right is meaningful given current state
    bool right_available() const {
        if (mode == Mode::SOURCE_SELECT) {
            // Can go to source page for the currently highlighted source.
            const source_id_t src = source_id_at(selected_source_value_index);
            return src >= 0 && midi_matrix_manager->get_source_page_index(src) >= 0;
        }
        if (mode == Mode::TARGET_SELECT) {
            // popup is always useful in target mode (connect/policy/disconnect-others)
            return sel_source >= 0;
        }
        return false;
    }

public:
    int actual_value_index = 0;
    int selected_source_index = -1;  // source_id chosen for TARGET_SELECT; -1 = in source-select mode

	MidiMatrixSelectorControl(const char *label)
		: SelectorControl(label, 0),
		connection_note_display("Connection notes", &connection_notes),
		#ifdef ENABLE_SCALES
			connection_keyboard(
				"Harmony",
				&conductor->global_scale_identity.scale_number,
				&conductor->global_scale_identity.root_note,
				&connection_notes,
				&connection_quantise_mode
			),
		#endif
		connection_debug_display("MIDI Output Debug", &connection_monitor) {
		connection_note_display.text_size = 1;
		connection_note_display.single_row = true;
		IF_MENU_PERF_PARTIAL_UPDATES(set_redraw_policy(REDRAW_ALWAYS);)
	}

	void on_hidden() override {
		stop_connection_monitor();
	}

    virtual const char* get_label_for_index(int index) {
        if (selected_source_index==-1)
            return midi_matrix_manager->get_label_for_source_id(source_id_at(index));
        else
            return midi_matrix_manager->get_label_for_target_id(target_id_at(index));
    }

    virtual void setter(int new_value) override {
        if (mode == Mode::SOURCE_SELECT) {
            selected_source_value_index = new_value;
            actual_value_index = new_value;
            selected_value_index = new_value;
            // Commit: enter target-select mode
            sel_source = source_id_at(new_value);
            selected_source_index = sel_source;
            mode = Mode::TARGET_SELECT;
            // Restore target cursor, clamped
            int tgt_count = (int)midi_matrix_manager->targets_count;
            if (selected_target_value_index >= tgt_count && tgt_count > 0)
                selected_target_value_index = tgt_count - 1;
            selected_value_index = selected_target_value_index;
        } else if (mode == Mode::TARGET_SELECT) {
            selected_target_value_index = new_value;
            selected_value_index = new_value;
            sel_target = target_id_at(new_value);
            // Toggle the connection
            toggle_connection_with_feedback(selected_source_index, sel_target);
        } else if (mode == Mode::CONTEXT_PANEL) {
            selected_context_index = new_value;
        }
    }

    virtual int getter() override {
        return selected_value_index;
    }

    virtual int get_num_available() {
        if (mode == Mode::SOURCE_SELECT)  return midi_matrix_manager->sources_count;
        if (mode == Mode::TARGET_SELECT)  return midi_matrix_manager->targets_count;
        if (mode == Mode::CONTEXT_PANEL)  return (int)PopupRow::_COUNT;
        return 0;
    }

    virtual bool knob_left() override {
        if (mode == Mode::SOURCE_SELECT) {
            int count = get_num_available();
            selected_source_value_index = wrap_index(selected_source_value_index - 1, count);
            selected_value_index = selected_source_value_index;
            actual_value_index = selected_source_value_index;
            return true;
        }
        if (mode == Mode::TARGET_SELECT) {
            int count = get_num_available();
            selected_target_value_index = wrap_index(selected_target_value_index - 1, count);
            selected_value_index = selected_target_value_index;
            return true;
        }
        if (mode == Mode::CONTEXT_PANEL) {
            int count = get_num_available();
            selected_context_index = wrap_index(selected_context_index - 1, count);
            selected_value_index = selected_context_index;
            return true;
        }
        return true;
    }

    virtual bool knob_right() override {
        if (mode == Mode::SOURCE_SELECT) {
            int count = get_num_available();
            selected_source_value_index = wrap_index(selected_source_value_index + 1, count);
            selected_value_index = selected_source_value_index;
            actual_value_index = selected_source_value_index;
            return true;
        }
        if (mode == Mode::TARGET_SELECT) {
            int count = get_num_available();
            selected_target_value_index = wrap_index(selected_target_value_index + 1, count);
            selected_value_index = selected_target_value_index;
            return true;
        }
        if (mode == Mode::CONTEXT_PANEL) {
            int count = get_num_available();
            selected_context_index = wrap_index(selected_context_index + 1, count);
            selected_value_index = selected_context_index;
            return true;
        }
        return true;
    }

    virtual bool button_select() override {
        if (mode == Mode::SOURCE_SELECT) {
            setter(selected_value_index);
            return false;  // don't close
        }
        if (mode == Mode::TARGET_SELECT) {
            setter(selected_value_index);
            return false;
        }
        if (mode == Mode::CONTEXT_PANEL) {
            selected_context_index = wrap_index(selected_value_index, get_num_available());
            if (selected_context_index < 0 || selected_context_index >= get_num_available())
                return false;
            PopupRow row = (PopupRow)selected_context_index;
            if (!popup_row_enabled(row))
                return false;

            switch (row) {
                case PopupRow::CONNECT_TOGGLE:
                    toggle_connection_with_feedback(sel_source, sel_target);
					if (routing().is_connected(sel_source, sel_target))
						start_connection_monitor();
                    break;
                case PopupRow::PAUSE_TOGGLE:
                    routing().toggle_pause(sel_source, sel_target);
                    break;
                case PopupRow::CHANNEL:
                    routing().cycle_channel(sel_source, sel_target);
                    break;
                case PopupRow::QUANTISE_MODE:
                    routing().cycle_quantise(sel_source, sel_target);
                    break;
                case PopupRow::JUMP_SOURCE:
					stop_connection_monitor();
                    menu->jump_to_page_with_return(routing().source_page(sel_source));
                    break;
                case PopupRow::JUMP_TARGET:
					stop_connection_monitor();
                    menu->jump_to_page_with_return(routing().target_page(sel_target));
                    break;
                case PopupRow::PAUSE_ALL_FROM_SOURCE:
                    popup_set_paused_bulk(true, true);
                    break;
                case PopupRow::RESUME_ALL_FROM_SOURCE:
                    popup_set_paused_bulk(true, false);
                    break;
                case PopupRow::PAUSE_ALL_TO_TARGET:
                    popup_set_paused_bulk(false, true);
                    break;
                case PopupRow::RESUME_ALL_TO_TARGET:
                    popup_set_paused_bulk(false, false);
                    break;
                case PopupRow::DISCONNECT_OTHER_SOURCES_TO_TARGET:
                    popup_disconnect_others_to_target();
                    break;
                case PopupRow::DISCONNECT_OTHER_TARGETS_FROM_SOURCE:
                    popup_disconnect_others_from_source();
                    break;
				case PopupRow::HISTORY_FREEZE:
					connection_monitor.copy_history(history_status);
					connection_monitor.set_frozen(!history_status.frozen);
					break;
				case PopupRow::HISTORY_CLEAR:
					connection_monitor.clear();
					break;
                default: break;
            }
            return false;
        }
        return flags.go_back_on_select;
    }

    virtual bool button_right() override {
        if (mode == Mode::SOURCE_SELECT) {
            // Update sel_source to the currently highlighted source
            sel_source = source_id_at(selected_value_index);
            sel_target = -1;
            enter_context_panel();
            return true;
        }
        if (mode == Mode::TARGET_SELECT) {
            sel_target = target_id_at(selected_value_index);
            enter_context_panel();
            return true;
        }
        return false;
    }

    virtual bool button_back() override {
        if (mode == Mode::CONTEXT_PANEL) {
			stop_connection_monitor();
            if (context_return_mode == Mode::SOURCE_SELECT) {
                mode = Mode::SOURCE_SELECT;
                sel_source = -1;
                sel_target = -1;
                selected_value_index = selected_source_value_index;
                actual_value_index = selected_source_value_index;
                return true;
            }
            mode = Mode::TARGET_SELECT;
            selected_value_index = selected_target_value_index;
            return true;
        }
        if (mode == Mode::TARGET_SELECT) {
            mode = Mode::SOURCE_SELECT;
            sel_source = -1;
            sel_target = -1;
            selected_source_index = -1;
            selected_value_index = selected_source_value_index;
            actual_value_index = selected_source_value_index;
            return true;
        }
        return false;  // exit to top menu
    }

    // ---- display helpers ----
    virtual int header(const char *text, Coord pos, bool selected = false, bool opened = false, int textSize = 0, unsigned int text_len = (unsigned int)-1) {
        // Draw current/last note for the highlighted target
        bool opened_on_target = opened && mode == Mode::TARGET_SELECT;

        if (opened_on_target) {
            char text_buf[MENU_C_MAX];
            MIDIOutputWrapper *w = midi_matrix_manager->get_target_for_id(target_id_at(selected_target_value_index));
            if (w) {
                snprintf(text_buf, sizeof(text_buf), "Current: %3s   Last: %3s", 
                    (char*)get_note_name_c(w->current_note, w->default_channel),
                    (char*)get_note_name_c(w->last_note, w->default_channel)
                );
            }
            return SelectorControl<int>::header(text_buf, pos, selected, opened, textSize, text_len);
        }
        return SelectorControl<int>::header(text, pos, selected, opened, textSize, text_len);
    }

    void display_context_panel(Coord pos) {
		if (
			sel_target >= 0
			&& midi_matrix_manager->connection_monitor != &connection_monitor
		) {
			start_connection_monitor();
		}
        tft->setTextSize(1);
        tft->setTextColor(C_WHITE, BLACK);
        const char *src_lbl = midi_matrix_manager->get_label_for_source_id(sel_source);
        const char *tgt_lbl = (sel_target >= 0) ? midi_matrix_manager->get_label_for_target_id(sel_target) : "--";
        tft->printf("%.20s ", src_lbl);
        tft->setTextColor(this->get_colour_for_target_id(sel_target), BLACK);
        tft->printf("-> %.17s\n", tgt_lbl);
        tft->setTextColor(C_WHITE, BLACK);
		const auto *policy = midi_matrix_manager->get_connection_policy(
			sel_source,
			sel_target
		);
		if (sel_target >= 0) {
			if (policy == nullptr) {
				tft->println("Disconnected");
			} else if (policy->paused) {
				tft->println("Paused");
			} else if (midi_matrix_manager->is_silenced(sel_source, sel_target)) {
				tft->println("Muted");
			} else {
				tft->println("Live");
			}
		} else {
			tft->println("-----");
		}
        selected_context_index = wrap_index(selected_value_index, get_num_available());

        for (int i = 0; i < get_num_available(); i++) {
            PopupRow row = (PopupRow)i;
            const bool enabled = popup_row_enabled(row);
            uint16_t fg = enabled ? C_WHITE : tft->halfbright_565(C_WHITE);
            colours(selected_context_index == i, fg, BLACK);
            tft->printf("  %-36.36s\n", popup_row_label(row));
        }
        colours(false, C_WHITE, BLACK);
        tft->setTextColor(tft->halfbright_565(C_WHITE), BLACK);
        tft->println("[turn]=scroll  [sel]=act/cycle  [back]=close");
		if (sel_target < 0)
			return;
		const int row_height = tft->getRowHeight();

		bool held_pitches[MIDI_NUM_NOTES] = {};
		const auto held = connection_monitor.copy_held(
			midi_matrix_manager->active_connection_notes,
			connection_held,
			MIDI_CONNECTION_NOTE_CAPACITY
		);
		for (uint16_t index = 0; index < held.count; ++index) {
			const auto &entry = connection_held[index];
			if (entry.emitted && is_valid_note(entry.output_pitch))
				held_pitches[entry.output_pitch] = true;
		}
		for (int pitch = 0; pitch < MIDI_NUM_NOTES; ++pitch) {
			const bool was_held = connection_notes.is_note_held(pitch);
			if (was_held && !held_pitches[pitch]) {
				connection_notes.held_note_off(pitch);
			} else if (!was_held && held_pitches[pitch]) {
				connection_notes.held_note_on(pitch, pitch);
			}
		}

		pos.y = tft->getCursorY();
		connection_note_display.tft = tft;
		connection_debug_display.tft = tft;
		#ifdef ENABLE_SCALES
			connection_keyboard.tft = tft;
			connection_quantise_mode = QUANTISE_MODE_NONE;
			if (policy != nullptr) {
				if (
					policy->quantise_mode == MIDIConnectionQuantiseMode::FORCE_SCALE
				) {
					connection_quantise_mode = QUANTISE_MODE_SCALE;
				} else if (
					policy->quantise_mode == MIDIConnectionQuantiseMode::FORCE_CHORD
				) {
					connection_quantise_mode = QUANTISE_MODE_CHORD;
				} else if (
					policy->quantise_mode == MIDIConnectionQuantiseMode::INHERIT_BEHAVIOUR
				) {
					connection_quantise_mode = conductor->get_global_quantise_mode();
				}
			}
			if (pos.y + row_height + 36 <= tft->height())
				pos.y = connection_keyboard.display(pos, false, false);
		#endif
		if (pos.y + row_height * 2 <= tft->height())
			pos.y = connection_note_display.display(pos, false, false);
		connection_debug_display.display_connection_history(pos);
    }

    // classic fixed display version
    virtual int display(Coord pos, bool selected, bool opened) override {
		if (
			!opened
			&& midi_matrix_manager->connection_monitor == &connection_monitor
		)
			stop_connection_monitor();
        pos.y = header(label, pos, selected, opened);
        num_values = this->get_num_available();
        tft->setTextSize(1);

        // ---- Full-screen panel modes ----
        if (opened && mode == Mode::CONTEXT_PANEL) {
            display_context_panel(pos);
            // [>] hint not needed in panel — physical button closes it (via button_back)
            return tft->getCursorY();
        }

        // ---- Normal matrix view ----
        int source_position[midi_matrix_manager->sources_count];
        int target_position[midi_matrix_manager->targets_count];

        byte source_processed_count[midi_matrix_manager->sources_count];
        byte target_processed_count[midi_matrix_manager->targets_count];
        memset(source_processed_count, 0, midi_matrix_manager->sources_count);
        memset(target_processed_count, 0, midi_matrix_manager->targets_count);

        bool opened_on_source = opened && mode == Mode::SOURCE_SELECT;
        bool opened_on_target = opened && mode == Mode::TARGET_SELECT;
        // Always anchor to the persistent cursor so the list position doesn't
        // jump when switching between unselected / source-select / target-select.
        // Lists are drawn in alphabetical order: loop counters and cursors are positions,
        // *_id_actual / cursor ids are real ids.
        const source_id_t relevant_source_id = source_id_at(selected_source_value_index);
        const target_id_t cursor_target_id = target_id_at(selected_target_value_index);

        int available_rows = (tft->height() - pos.y) / tft->getRowHeight();

        int lowest_y = pos.y;
        uint16_t halfbright_white = tft->halfbright_565(C_WHITE);

        // Source column (left)
        for (int source_pos = 0; source_pos < midi_matrix_manager->sources_count; source_pos++) {
            const source_id_t source_id_actual = source_id_at(
                (source_pos + selected_source_value_index + (available_rows*2)) % midi_matrix_manager->sources_count
            );
            const bool is_highlighted = opened_on_source && source_id_actual == relevant_source_id;

            int col = !opened || opened_on_source ? C_WHITE : halfbright_white;
            if (opened_on_target && source_id_actual == (source_id_t)selected_source_index)
                col = GREEN;
            else if (opened_on_target && midi_matrix_manager->is_connected(source_id_actual, cursor_target_id))
                col = this->get_colour_for_target_id(cursor_target_id);

            bool show_right_hint = is_highlighted && right_available();
            colours(is_highlighted, col, BLACK);
            tft->printf("%13s", (char*)midi_matrix_manager->get_label_for_source_id(source_id_actual));
            tft->println();
            source_position[source_id_actual] = tft->getCursorY() - (tft->getRowHeight()/2);
        }
        lowest_y = tft->getCursorY();

        // Target column (right)
        tft->setCursor(0, pos.y);
        // Always use the persistent target cursor as scroll anchor (no jump on mode switch).
        int y = pos.y;
        for (int target_pos = 0; target_pos < midi_matrix_manager->targets_count; target_pos++) {
            const target_id_t target_id_actual = target_id_at(
                (target_pos + selected_target_value_index + (available_rows*2)) % midi_matrix_manager->targets_count
            );

            const uint16_t target_colour = this->get_colour_for_target_id(target_id_actual);
            const uint16_t half_target_colour = tft->halfbright_565(target_colour);
            const bool connected_to_relevant = (opened_on_source || opened_on_target)
                                              && midi_matrix_manager->is_connected(relevant_source_id, target_id_actual);
            const bool is_highlighted_target = opened_on_target && target_id_actual == cursor_target_id;

            bool show_right_hint_tgt = is_highlighted_target && right_available();

            colours(
                is_highlighted_target,
                !opened || connected_to_relevant || is_highlighted_target ? target_colour : half_target_colour, 
                BLACK
            ); 
            
            tft->setCursor((tft->width()/2), y);
            {
                const char *tgt_base = midi_matrix_manager->get_label_for_target_id(target_id_actual);
                // Policy indicator: only when connected, fixed-channel only, shown LEFT of label
                const bool connected_here = selected_source_index >= 0
                    && midi_matrix_manager->is_connected(selected_source_index, target_id_actual);
                if (connected_here && selected_source_index >= 0) {
                    const auto *pol = midi_matrix_manager->get_connection_policy(selected_source_index, target_id_actual);
                    if (pol && pol->paused)
                        snprintf(ctx_scratch, sizeof(ctx_scratch), "[P]%-16.16s", tgt_base);
                    else if (pol && pol->fixed_channel > 0)
                        snprintf(ctx_scratch, sizeof(ctx_scratch), "[%2u]%-14.14s", pol->fixed_channel, tgt_base);
                    else
                        snprintf(ctx_scratch, sizeof(ctx_scratch), "%-19.19s", tgt_base);
                    tgt_base = ctx_scratch;
                }
                tft->printf("%-19.19s", tgt_base);
            }

            target_position[target_id_actual] = tft->getCursorY();
            tft->println();

            // Draw connection lines
            for (int source_pos = 0; source_pos < midi_matrix_manager->sources_count; source_pos++) {
                const source_id_t source_id_actual = source_id_at(
                    (source_pos + selected_source_value_index + (available_rows*2)) % midi_matrix_manager->sources_count
                );
                if (!midi_matrix_manager->is_connected(source_id_actual, target_id_actual)) continue;

                const bool is_opened_target_and_relevant = opened_on_target && relevant_source_id == source_id_actual;
                uint16_t line_colour;
                if (is_opened_target_and_relevant)
                    line_colour = GREEN;
                else {
                    const bool use_full = !opened ||
                        (opened_on_source && relevant_source_id == source_id_actual) ||
                        (opened_on_target && target_id_actual == cursor_target_id);
                    line_colour = use_full ? target_colour : half_target_colour;
                }

                int pixels_per_source = source_processed_count[source_id_actual] % tft->getRowHeight();
                int pixels_per_target = target_processed_count[target_id_actual] % tft->getRowHeight();
                int source_y_offset = pixels_per_source + (tft->getRowHeight()/4);
                int target_y_offset = pixels_per_target + (tft->getRowHeight()/4);
                tft->drawLine(tft->characterWidth()*13, source_position[source_id_actual]+source_y_offset,
                              tft->characterWidth()*14, source_position[source_id_actual]+source_y_offset, line_colour);
                tft->drawLine(tft->characterWidth()*14, source_position[source_id_actual]+source_y_offset,
                              (tft->width()/2)-(tft->characterWidth()*2), target_position[target_id_actual]+target_y_offset, line_colour);
                tft->drawLine((tft->width()/2)-(tft->characterWidth()*2), target_position[target_id_actual]+target_y_offset,
                              (tft->width()/2)-(tft->characterWidth()*1), target_position[target_id_actual]+target_y_offset, line_colour);

                source_processed_count[source_id_actual]++;
                target_processed_count[target_id_actual]++;
            }
            y = tft->getCursorY();
        }
        if (y > lowest_y) lowest_y = y;
        if (tft->getCursorX() > 0) tft->println((char*)"");

        if (opened && right_available() && (mode == Mode::SOURCE_SELECT || mode == Mode::TARGET_SELECT)) {
            tft->setTextSize(1);
            const int hint_w = tft->characterWidth() * 3;
            // getRowHeight() = singleRowHeight*(1+size) but actual rendered height = singleRowHeight*size,
            // so use the latter to land on the true last row.
            const int hint_h = tft->getSingleRowHeight() * max(1, tft->getTextSize());
            tft->setCursor(tft->width() - hint_w, tft->height() - hint_h);
            tft->setTextColor(tft->halfbright_565(C_WHITE), BLACK);
            tft->print("[>]");
            colours(false, C_WHITE, BLACK);
        }

        return lowest_y;
    }
};
