#pragma once

#include "midi/midi_out_wrapper.h"
#include "midi/midi_connection_monitor.h"
#include "midi/midi_connection_store.h"

// #ifdef DEBUG_MIDI_WRAPPER

#include "menuitems.h"

class MIDIOutputWrapperDebugMenuItem : public MenuItem {
    public:
        MIDIOutputWrapper *target;
		MIDIConnectionMonitor *connection_monitor = nullptr;
		MIDIConnectionMonitor::HistorySnapshot connection_history;

        MIDIOutputWrapperDebugMenuItem(const char *label, MIDIOutputWrapper *target) : MenuItem(label), target(target) {
            if (target!=nullptr)
                target->set_log_message_mode(true);
        }

		MIDIOutputWrapperDebugMenuItem(
			const char *label,
			MIDIConnectionMonitor *monitor
		) : MenuItem(label), target(nullptr), connection_monitor(monitor) {}

        bool prompting = false;
        virtual bool action_opened() override {
			if (connection_monitor != nullptr)
				return false;
            prompting = true;
            return true;
        }
        virtual bool button_back() override {
            return false;
        }
        virtual bool button_select() override {
			if (connection_monitor != nullptr)
				return false;
            if (prompting && target->message_history!=nullptr) {
                memset(target->message_history, 0, sizeof(message_history_t)*target->message_history_size);
                prompting = false;
                return false;
            }
            return true;
        }

        virtual int display(Coord pos, bool selected, bool opened) override {
			if (connection_monitor != nullptr)
				return display_connection_history(pos);
            if (prompting) {
                tft->println("press again to clear!");
                pos.y = tft->getCursorY();
            } else {
                pos.y = header(label, pos, selected, opened);
            }
            if (target==nullptr) {
                tft->println("Error: No target wrapper set!");
                return tft->getCursorY();
            }

            if (target->message_history==nullptr) {
                tft->println("Debug not initialised");
                return tft->getCursorY();
            }

            tft->printf("Tick : Type  Ch   Pitch   Vel   [%i/%i]\n", target->next_message_history_index, target->message_history_size);

            // so we want to start rendering from the previously logged message...
            int start_at = target->next_message_history_index - 1;
            if (start_at<0) 
                start_at = target->message_history_size - 1;

            //tft->printf("Starting at history index %i and moving through to %i\n", start_at, target->message_history_size-1);

            for (int i = 0 ; i < target->message_history_size ; i++) {
                int actual = (start_at + i + 1) % target->message_history_size;
                message_history_t *current = &target->message_history[actual];
                //tft->printf("actual is %i, type is %02x\n", actual, current->type);

                if (current->type>0) {
                    //Serial.printf("Rendering message from history index %i/%i: ticks=%u, type=%02x, channel=%i, pitch=%i, velocity=%i\n", actual, target->message_history_size-1, current->ticks, current->type, current->channel, current->pitch, current->velocity);
                    const char *type_name = "??";
                    if (current->type==midi::NoteOn)
                        type_name = "On";
                    else if (current->type==midi::NoteOff)
                        type_name = "Off";
                    else 
                        type_name = "??";
                    tft->printf("%5lu: %3s   ", current->ticks, (char*)type_name);
                    tft->printf("%2i  ", current->channel);
                    tft->printf("%3i %3s", current->pitch, (char*)get_note_name_c(current->pitch));
                    tft->printf("  %i\n", current->velocity);
                }
            }

            return tft->getCursorY();
        }

		int display_connection_history(Coord pos) {
			connection_monitor->copy_history(connection_history);
			tft->setCursor(pos.x, pos.y);
			tft->setTextSize(1);
			colours(false, C_WHITE, BLACK);
			const int row_height = tft->getRowHeight();
			if (pos.y + row_height > tft->height())
				return pos.y;

			tft->printf(
				"MIDI Output Debug%s  lost:%lu\n",
				connection_history.frozen ? " [frozen]" : "",
				(unsigned long)connection_history.overwritten
			);
			const int available = (tft->height() - tft->getCursorY()) / row_height;
			if (connection_history.count == 0 && available > 0) {
				tft->println("Waiting for new notes");
				return tft->getCursorY();
			}

			int start = connection_history.count - available;
			if (start < 0)
				start = 0;

			for (int index = start; index < connection_history.count; ++index) {
				const auto &event = connection_history.events[index];
				const char *kind = midi_note_trace_kind_name(event.kind);
				if (event.kind == MIDINoteTraceKind::PAIRED_ON) {
					kind = event.emitted ? "On" : "Drop";
				} else if (event.kind == MIDINoteTraceKind::PAIRED_OFF) {
					kind = "Off";
				} else if (event.kind == MIDINoteTraceKind::SEND_ON) {
					kind = "HandOn";
				} else if (event.kind == MIDINoteTraceKind::SEND_OFF) {
					kind = "HandOff";
				} else if (event.kind == MIDINoteTraceKind::PAUSED_ON) {
					kind = event.paused ? "PausedOn" : "MutedOn";
				} else if (event.kind == MIDINoteTraceKind::PAUSED_OFF) {
					kind = event.paused ? "PausedOff" : "MutedOff";
				}
				const char *quantise = "off";
				const auto mode = static_cast<MIDIConnectionQuantiseMode>(event.quantise);
				if (mode == MIDIConnectionQuantiseMode::FORCE_SCALE) {
					quantise = "scale";
				} else if (mode == MIDIConnectionQuantiseMode::FORCE_CHORD) {
					quantise = "chord";
				} else if (mode == MIDIConnectionQuantiseMode::INHERIT_BEHAVIOUR) {
					if (event.global_quantise == QUANTISE_MODE_SCALE) {
						quantise = "iScale";
					} else if (event.global_quantise == QUANTISE_MODE_CHORD) {
						quantise = "iChord";
					}
				}
				if (
					event.kind == MIDINoteTraceKind::TARGET_ON
					|| event.kind == MIDINoteTraceKind::TARGET_OFF
					|| event.kind == MIDINoteTraceKind::TARGET_RANGE_DROP
					|| event.kind == MIDINoteTraceKind::TARGET_TUNING_DROP
				) {
					const char *outcome = "B+";
					if (event.kind == MIDINoteTraceKind::TARGET_OFF)
						outcome = "B-";
					else if (event.kind == MIDINoteTraceKind::TARGET_RANGE_DROP)
						outcome = "D:R";
					else if (event.kind == MIDINoteTraceKind::TARGET_TUNING_DROP)
						outcome = "D:T";

					const bool range_changed = event.target_input_pitch != event.range_pitch;
					const bool tuning_changed = event.range_pitch != event.target_pitch;
					tft->printf(
						"%s %i>%i>%i %u>%u v%u %s%s%s%s\n",
						outcome,
						event.input_pitch,
						event.output_pitch,
						event.target_pitch,
						event.input_channel,
						event.output_channel,
						event.velocity,
						quantise,
						event.output_pitch != event.target_input_pitch ? " X" : "",
						range_changed ? " R" : "",
						tuning_changed && event.range_pitch >= 0 ? " T" : ""
					);
				} else {
					tft->printf(
						"%-10.10s %3i>%3i %2u>%2u v%3u %s\n",
						kind,
						event.input_pitch,
						event.output_pitch,
						event.input_channel,
						event.output_channel,
						event.velocity,
						quantise
					);
				}
			}
			return tft->getCursorY();
		}
};

// #endif