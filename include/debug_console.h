#pragma once

#include <Arduino.h>
#include <ctype.h>

#include <debug.h>
#include <TimeLib.h>

#include "project.h"
#include "storage.h"
#ifdef ENABLE_SESSION
    #include "session_controller.h"
#endif
#include "midi/midi_note_debug_console.h"
#include "interfaces/interfaces.h"
#ifdef ENABLE_USB
    #include <USBHost_t36.h>
    #include "usb/multi_usb_handlers.h"
#endif

void debug_euclidian_lock();
void debug_euclidian_shuffle(uint8_t);
void debug_euclidian_simples();
void set_bpm(float new_bpm);

#if defined(USE_UCLOCK) && defined(UCLOCK_ENABLE_TRACE)
extern bool uclock_trace_output_enabled;
#endif

bool pass_debug = true;

char serial_buffer[1024];
unsigned int serial_buffer_index = 0;

bool serial_connected = false;

static inline bool is_snapshot_type(const char *type) {
    return strcmp(type, "snapshot") == 0 || strcmp(type, "scene") == 0;
}

uint32_t list_files_in_directory(const char *path, int max_depth = 8, int current_depth = 0) {
    if (current_depth > max_depth) {
        Serial_printf("Max directory depth of %i reached at path: %s\n", max_depth, path);
        return 0;
    }
    File dir = SD.open(path);
    if (!dir) {
        Serial_printf("Error opening directory %s\n", path);
        return 0;
    }
    uint32_t total_size = 0;
    while (File entry = dir.openNextFile()) {
        for (int i = 0; i < current_depth; i++)
            Serial_print("\t");
        Serial_printf("%s%s (%lu bytes)\n", entry.name(), entry.isDirectory() ? "/" : "", entry.size());
        total_size += entry.size();
        if (entry.isDirectory()) {
            char subpath[256];
            snprintf(subpath, sizeof(subpath), "%s/%s", path, entry.name());
            total_size += list_files_in_directory(subpath, max_depth, current_depth + 1);
        }
    }
    return total_size;
}

bool execute_command(const char *command_line) {
    // parse and execute the command, return true if command was recognized and executed, false if unknown command

    char command[64];
    char arg1[64], arg2[64];

    // split command line into command, arg1 and arg2 (arg2 contains the remainder)
    command[0] = arg1[0] = arg2[0] = '\0';
    const char *p = command_line;
    // skip leading whitespace
    while (*p && isspace((unsigned char)*p)) p++;
    // first word -> command
    const char *start = p;
    while (*p && !isspace((unsigned char)*p)) p++;
    size_t len = p - start;
    if (len > 0) {
        if (len >= sizeof(command)) len = sizeof(command) - 1;
        memcpy(command, start, len);
        command[len] = '\0';
    }
    // skip whitespace before arg1
    while (*p && isspace((unsigned char)*p)) p++;
    // second word -> arg1
    start = p;
    while (*p && !isspace((unsigned char)*p)) p++;
    len = p - start;
    if (len > 0) {
        if (len >= sizeof(arg1)) len = sizeof(arg1) - 1;
        memcpy(arg1, start, len);
        arg1[len] = '\0';
    }
    // skip whitespace before arg2 (the remainder)
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p) {
        // copy the rest of the line into arg2
        strncpy(arg2, p, sizeof(arg2) - 1);
        arg2[sizeof(arg2) - 1] = '\0';
        // trim trailing CR/LF
        char *t = arg2 + strlen(arg2) - 1;
        while (t >= arg2 && (*t == '\n' || *t == '\r')) { *t = '\0'; t--; }
    }

    Serial_printf("Received command: '%s', arg1: '%s', arg2: '%s'\n", command, arg1, arg2);
    
    if (strcmp(command, "notes") == 0) {
        execute_midi_note_debug_command(midi_matrix_manager, arg1, arg2);
        return true;
#ifdef ENABLE_SESSION
    } else if (strcmp(command, "session") == 0) {
        const char* subcommand = arg1;
        if (*subcommand == '\0' || strcmp(subcommand, "status") == 0 || strcmp(subcommand, "show") == 0) {
            Serial_printf("Session scene=%u lane=%u quantize=%s revision=%lu\n",
                (unsigned)session_controller.selected_scene() + 1,
                (unsigned)session_controller.selected_lane() + 1,
                SessionController::quantize_label(session_controller.quantize_mode()),
                (unsigned long)session_controller.revision());
            Serial_printf("targets=%u capture_pending=%u recall_pending=%u\n",
                (unsigned)session_controller.target_count(),
                session_controller.capture_pending() ? 1u : 0u,
                session_controller.recall_pending() ? 1u : 0u);
            for (uint8_t lane = 0; lane < SessionController::lane_count; ++lane) {
                const auto* target = session_controller.lane_target(lane);
                const char* mode = session_controller.lane_mode(lane) == SessionController::LaneMode::Solo ? "solo" :
                    (session_controller.lane_mode(lane) == SessionController::LaneMode::Muted ? "mute" : "normal");
                const uint8_t active = session_controller.active_scene(lane);
                Serial_printf("lane %u target=%s active_scene=%u mode=%s baseline=%u led=0x%04X\n",
                    (unsigned)lane + 1,
                    target ? target->label : "unassigned",
                    active == SessionController::unassigned ? 0u : (unsigned)active + 1u,
                    mode,
                    session_controller.lane_baseline_ready(lane) ? 1u : 0u,
                    (unsigned)session_controller.lane_led_colour(lane));
            }
            for (uint8_t target = 0; target < session_controller.target_count(); ++target) {
                const auto* item = session_controller.target(target);
                if (item) Serial_printf("target %u id=%s label=%s led=0x%04X\n",
                    (unsigned)target + 1, item->id, item->label, (unsigned)item->led_colour);
            }
            for (uint8_t lane = 0; lane < SessionController::lane_count; ++lane) {
                uint8_t clips = 0;
                for (uint8_t scene = 0; scene < SessionController::scene_count; ++scene)
                    if (session_controller.cell_available(scene, lane)) ++clips;
                if (clips) Serial_printf("lane %u captured_clips=%u\n", (unsigned)lane + 1, (unsigned)clips);
            }
            if (session_controller.recall_pending()) {
                Serial_printf("queue lane=%u scene=%u stop=%u\n",
                    (unsigned)session_controller.queued_lane() + 1,
                    session_controller.queued_scene() == SessionController::unassigned
                        ? 0u : (unsigned)session_controller.queued_scene() + 1u,
                    session_controller.stop_pending() ? 1u : 0u);
            }
            return true;
        } else if (strcmp(subcommand, "focus") == 0) {
            int scene = 0, lane = 0;
            if (sscanf(arg2, "%i %i", &scene, &lane) != 2
                    || !session_controller.focus((uint8_t)(scene - 1), (uint8_t)(lane - 1))) {
                Serial_println("Usage: session focus <scene 1-10> <lane 1-8>");
                return true;
            }
            Serial_printf("Session focused scene=%i lane=%i\n", scene, lane);
            return true;
        } else if (strcmp(subcommand, "lane") == 0) {
            int lane = 0;
            char mode_text[16] = "";
            if (sscanf(arg2, "%i %15s", &lane, mode_text) != 2
                    || lane < 1 || lane > SessionController::lane_count) {
                Serial_println("Usage: session lane <1-8> <normal|solo|mute>");
                return true;
            }
            SessionController::LaneMode mode = SessionController::LaneMode::Normal;
            if (strcmp(mode_text, "solo") == 0) mode = SessionController::LaneMode::Solo;
            else if (strcmp(mode_text, "mute") == 0 || strcmp(mode_text, "muted") == 0)
                mode = SessionController::LaneMode::Muted;
            else if (strcmp(mode_text, "normal") != 0) {
                Serial_println("Usage: session lane <1-8> <normal|solo|mute>");
                return true;
            }
            session_controller.set_lane_mode((uint8_t)(lane - 1), mode);
            Serial_printf("Lane %i mode=%s\n", lane, mode_text);
            return true;
        } else if (strcmp(subcommand, "quantize") == 0) {
            SessionController::QuantizeMode mode = SessionController::QuantizeMode::OneBar;
            if (strcmp(arg2, "none") == 0) mode = SessionController::QuantizeMode::None;
            else if (strcmp(arg2, "8") == 0 || strcmp(arg2, "8bar") == 0) mode = SessionController::QuantizeMode::EightBars;
            else if (strcmp(arg2, "4") == 0 || strcmp(arg2, "4bar") == 0) mode = SessionController::QuantizeMode::FourBars;
            else if (strcmp(arg2, "2") == 0 || strcmp(arg2, "2bar") == 0) mode = SessionController::QuantizeMode::TwoBars;
            else if (strcmp(arg2, "1") == 0 || strcmp(arg2, "1bar") == 0) mode = SessionController::QuantizeMode::OneBar;
            else if (strcmp(arg2, "1/4") == 0 || strcmp(arg2, "quarter") == 0) mode = SessionController::QuantizeMode::Quarter;
            else if (strcmp(arg2, "1/8") == 0 || strcmp(arg2, "eighth") == 0) mode = SessionController::QuantizeMode::Eighth;
            else if (strcmp(arg2, "1/16") == 0 || strcmp(arg2, "sixteenth") == 0) mode = SessionController::QuantizeMode::Sixteenth;
            else {
                Serial_println("Usage: session quantize <none|8|4|2|1|1/4|1/8|1/16>");
                return true;
            }
            session_controller.set_quantize_mode(mode);
            Serial_printf("%s\n", SessionController::quantize_label(mode));
            return true;
        } else if (strcmp(subcommand, "capture") == 0) {
            int scene = 0, lane = 0;
            if (sscanf(arg2, "%i %i", &scene, &lane) != 2) {
                scene = session_controller.selected_scene() + 1;
                lane = session_controller.selected_lane() + 1;
            }
            if (scene >= 1 && scene <= SessionController::scene_count
                    && lane >= 1 && lane <= SessionController::lane_count)
                session_controller.focus((uint8_t)(scene - 1), (uint8_t)(lane - 1));
            request_session_capture(false);
            Serial_printf("Capture requested scene=%i lane=%i\n", scene, lane);
            return true;
        } else if (strcmp(subcommand, "launch") == 0) {
            int scene = 0, lane = 0;
            if (sscanf(arg2, "%i %i", &scene, &lane) != 2) {
                scene = session_controller.selected_scene() + 1;
                lane = session_controller.selected_lane() + 1;
            }
            if (scene >= 1 && scene <= SessionController::scene_count
                    && lane >= 1 && lane <= SessionController::lane_count) {
                session_controller.focus((uint8_t)(scene - 1), (uint8_t)(lane - 1));
                request_session_recall(false);
                Serial_printf("Launch requested scene=%i lane=%i\n", scene, lane);
            } else {
                Serial_println("Usage: session launch <scene 1-10> <lane 1-8>");
            }
            return true;
        } else if (strcmp(subcommand, "stop") == 0) {
            int lane = arg2[0] ? atoi(arg2) : (int)session_controller.selected_lane() + 1;
            if (lane >= 1 && lane <= SessionController::lane_count) {
                session_controller.focus(session_controller.selected_scene(), (uint8_t)(lane - 1));
                request_session_recall(true);
                Serial_printf("Stop requested lane=%i\n", lane);
            } else {
                Serial_println("Usage: session stop <lane 1-8>");
            }
            return true;
        }
        Serial_println("Usage: session <status|focus|lane|quantize|capture|launch|stop>");
        return true;
#endif
    } else if (strcmp(command, "gate") == 0) {
        int bank = atoi(arg1);
        int gate = 0;
        char state_text[16] = "";
        if (sscanf(arg2, "%i %15s", &gate, state_text) != 2) {
            Serial_println("Usage: gate <bank> <gate> <on|off|pulse>");
            return true;
        }
        if (
            gate_manager == nullptr
            || bank < 0
            || bank >= gate_manager->num_banks
            || gate_manager->banks[bank] == nullptr
            || gate < 0
            || gate >= gate_manager->banks[bank]->num_gates
        ) {
            Serial_printf("Invalid gate bank/gate: bank=%i gate=%i\n", bank, gate);
            return true;
        }

        bool state = false;
        if (strcmp(state_text, "on") == 0 || strcmp(state_text, "1") == 0) {
            state = true;
        } else if (strcmp(state_text, "off") == 0 || strcmp(state_text, "0") == 0) {
            state = false;
        } else if (strcmp(state_text, "pulse") == 0) {
            gate_manager->send_gate(bank, gate, true);
            gate_manager->update();
            delay(20);
            gate_manager->send_gate(bank, gate, false);
            gate_manager->update();
            Serial_printf("Gate pulse: bank=%i gate=%i on=1 off=0\n", bank, gate);
            return true;
        } else {
            Serial_println("Usage: gate <bank> <gate> <on|off|pulse>");
            return true;
        }

        gate_manager->send_gate(bank, gate, state);
        gate_manager->update();
        Serial_printf("Gate set: bank=%i gate=%i state=%u\n", bank, gate, state ? 1 : 0);
        return true;
    } else if (strcmp(command, "debug") == 0) {
        if (strcmp(arg1, "on") == 0) {
            pass_debug = true;
            Serial_println("Debug output enabled");
        } else if (strcmp(arg1, "off") == 0) {
            pass_debug = false;
            Serial_println("Debug output disabled");
        } else {
            Serial_println("Usage: debug <on|off>");
        }
        return true;
    } else if (strcmp(command, "ping") == 0) {
        Serial_println("pong");
        return true;
    } else if (strcmp(command, "status") == 0) {
        Serial_println("Status: All systems nominal.");
        Serial_printf("Current project: %i, selected scene: %i\n", project->current_project_number, project->selected_scene_number);
        Serial_printf("Free RAM: %i bytes\n", freeRam());
        Serial_printf("SD card present: %s\n", SD.begin(BUILTIN_SDCARD) ? "yes" : "no");

        SL_TreeCounts sl_tree_counts_all = sl_count_tree(project->save_tree);
        Serial_printf("Savetree counts - nodes: %lu, settings: %lu, bytes: %lu\n", sl_tree_counts_all.nodes, sl_tree_counts_all.settings, sl_tree_counts_all.bytes);
        SL_TreeCounts sl_tree_counts_scene = sl_count_tree(project->save_tree, false, SL_SCOPE_SCENE);
        SL_TreeCounts sl_tree_counts_project = sl_count_tree(project->save_tree, false, SL_SCOPE_PROJECT);
        SL_TreeCounts sl_tree_counts_routing = sl_count_tree(project->save_tree, false, SL_SCOPE_ROUTING);
        SL_TreeCounts sl_tree_counts_system = sl_count_tree(project->save_tree, false, SL_SCOPE_SYSTEM);
        Serial_printf("Savetree counts by scope:\n");
        Serial_printf("  SCENE - nodes: %lu, settings: %lu, bytes: %lu\n", sl_tree_counts_scene.nodes, sl_tree_counts_scene.settings, sl_tree_counts_scene.bytes);
        Serial_printf("  PROJECT - nodes: %lu, settings: %lu, bytes: %lu\n", sl_tree_counts_project.nodes, sl_tree_counts_project.settings, sl_tree_counts_project.bytes);
        Serial_printf("  ROUTING - nodes: %lu, settings: %lu, bytes: %lu\n", sl_tree_counts_routing.nodes, sl_tree_counts_routing.settings, sl_tree_counts_routing.bytes);
        Serial_printf("  SYSTEM - nodes: %lu, settings: %lu, bytes: %lu\n", sl_tree_counts_system.nodes, sl_tree_counts_system.settings, sl_tree_counts_system.bytes);

        return true;
    } else if (strcmp(command, "reset") == 0) {
        Serial_println("Resetting device...");
        reset_teensy(); // This is a Teensy-specific function to reset the device
        return true;
    } else if (strcmp(command, "FLASH") == 0) {
        _reboot_Teensyduino_(); // run bootloader
        return true;
    } else if (strcmp(command, "free_ram") == 0) {
        debug_free_ram();
        return true;
#ifdef ENABLE_USB
    } else if (strcmp(command, "usb_pool") == 0) {
        uint32_t devices, pipes, transfers, strings;
        USBHost::countFree(devices, pipes, transfers, strings);
        Serial_printf("USB free pools: devices=%lu, pipes=%lu, transfers=%lu, strings=%lu\n",
                      (unsigned long)devices, (unsigned long)pipes,
                      (unsigned long)transfers, (unsigned long)strings);
        if (devices == UINT32_MAX || pipes == UINT32_MAX || transfers == UINT32_MAX || strings == UINT32_MAX)
            Serial_println("USB free-list corruption: UINT32_MAX counts are invalid; run usb_debug for details");
        return true;
    } else if (strcmp(command, "usb_debug") == 0) {
        dump_usb_diagnostics();
        return true;
    } else if (strcmp(command, "usb_debug_log") == 0) {
        storage::dump_usb_diagnostic_log();
        return true;
    } else if (strcmp(command, "usb_debug_clearerror") == 0) {
        USBHost::clearDiagnosticInfo();
        return true;
    } else if (strcmp(command, "usb_debug_clearlog") == 0) {
        storage::clear_usb_diagnostic_log();
        return true;
    #if defined(ENABLE_USB_WATCHDOG) && USBHOST_T36_ENABLE_DIAGNOSTICS
        } else if (strcmp(command, "usb_debug_test") == 0) {
            if (strcmp(arg1, "reset") != 0 && strcmp(arg1, "watchdog") != 0) {
                Serial_println("Usage: usb_debug_test <reset|watchdog> (reboots; unsaved changes lost)");
                return true;
            }
            Serial_println("Writing retention test marker; rebooting (watchdog: within 8 seconds)");
            Serial_flush();
            USBHost::setDiagnosticPhase(USBHost::DiagnosticPhase::RetentionTest);
            if (strcmp(arg1, "watchdog") == 0) {
                for (;;) { __asm__ volatile("nop"); }
            }
            reset_teensy();
            return true;
    #endif
    } else if (strcmp(command, "usb_tx") == 0) {
        for (unsigned int port = 0; port < NUM_USB_MIDI_DEVICES; port++) {
            MIDIDeviceBase *device = usb_midi_slots[port].device;
            Serial_printf("USB MIDI port=%u id=%04X:%04X queue_ready=%u pending=%u realtime_pending=%u dropped=%lu realtime_dropped=%lu\n",
                          port, device->idVendor(), device->idProduct(),
                          (unsigned int)device->hasTransmitQueueStorage(),
                          (unsigned int)device->getTransmitPendingCount(),
                          (unsigned int)device->getRealtimeTransmitPendingCount(),
                          (unsigned long)device->getTransmitDropCount(),
                          (unsigned long)device->getRealtimeTransmitDropCount());
        }
        return true;
#endif
    } else if (strcmp(command, "crashlog") == 0) {
        dump_crashreport_log();
        return true;
    } else if (strcmp(command, "clearcrashlog") == 0) {
        clear_crashreport_log();
        return true;
    } else if (strcmp(command, "listbehaviours") == 0) {
        Serial_println("Behaviours:");
        for (auto* b : *behaviour_manager->behaviours) {
            Serial_printf(
                "  Label: '%s', Type: '%s', Indicator: '%s'\n", 
                b->get_label(), 
                b->getType() == BehaviourType::serial ? "Serial" : 
                b->getType() == BehaviourType::usb ? "USBMIDI" : 
                b->getType() == BehaviourType::usbserial ? "USBSerial" :
                b->getType() == BehaviourType::usbserialmidi ? "USBSerialMIDI" :
                b->getType() == BehaviourType::virt ? "Virtual" : "Undefined",
                b->get_indicator()
            );
        }
        return true;
    } else if (strcmp(command, "playnote") == 0 || strcmp(command, "stopnote") == 0) {
        // take a behaviour label and note number as arguments, find the behaviour and play/stop the note on it (for testing)
        if (arg1[0] == '\0' || arg2[0] == '\0') {
            Serial_println("Usage: playnote|stopnote <behaviour_label> <note_number>");
            return true;
        }
        DeviceBehaviourUltimateBase* b = behaviour_manager->find_behaviour_for_label(arg1);
        if (b == nullptr) {
            Serial_printf("No behaviour found with label '%s'\n", arg1);
            return true;
        }
        int8_t note_number = atoi(arg2);
        if (is_valid_note(note_number)) {
            if (strcmp(command, "playnote") == 0)
                b->sendNoteOn(note_number, MIDI_MAX_VELOCITY, b->current_channel);
            else if (strcmp(command, "stopnote") == 0)
                b->sendNoteOff(note_number, MIDI_MAX_VELOCITY, b->current_channel);
            Serial_printf("%s note %i on behaviour '%s'\n", strcmp(command, "playnote") == 0 ? "Played" : "Stopped", note_number, arg1);
        } else {
            Serial_printf("Invalid note number: %i\n", note_number);
        }
        return true;
    } else if (strcmp(command, "dintest") == 0) {
        // send a raw note (and clock burst) directly to DIN output(s), bypassing behaviours and the matrix
        static const uint8_t teensy41_uart_tx_pins[8] = { 1, 8, 14, 17, 20, 24, 29, 35 };
        int first = 1, last = NUM_MIDI_OUTS;
        if (arg1[0] != '\0' && strcmp(arg1, "all") != 0) {
            first = last = atoi(arg1);
            if (first < 1 || first > NUM_MIDI_OUTS) {
                Serial_printf("Usage: dintest <1-%i|all> [channel]\n", NUM_MIDI_OUTS);
                return true;
            }
        }
        int channel = arg2[0] != '\0' ? atoi(arg2) : 1;
        if (channel < 1 || channel > 16) channel = 1;
        for (int port = first; port <= last; port++) {
            Serial_printf("dintest: MIDI%i (UART TX pin %i) ch %i: note 60 on/off + 24 clocks\n",
                port, teensy41_uart_tx_pins[(port - 1) & 7], channel);
            Serial_flush();
            midi_out_serial[port - 1]->sendNoteOn(60, 100, channel);
            for (int i = 0; i < 24; i++) {
                midi_out_serial[port - 1]->sendRealTime(midi::Clock);
                delay(10);
            }
            midi_out_serial[port - 1]->sendNoteOff(60, 0, channel);
            if (port < last) delay(300);
        }
        return true;
    } else if (strcmp(command, "setdebugbehaviour") == 0) {
        if (arg1[0] == '\0') {
            Serial_println("Usage: setdebugbehaviour <label> <on|off> (toggles debug output on/off)");
            return true;
        }

        char label[64];
        char debug_action[16];
        snprintf(label, sizeof(label), "%s", arg1);
        debug_action[0] = '\0';

        if (arg2[0] != '\0') {
            char *action = arg2 + strlen(arg2);
            while (action > arg2 && isspace((unsigned char)action[-1])) {
                --action;
            }
            *action = '\0';

            char *space = action;
            while (space > arg2 && !isspace((unsigned char)space[-1])) {
                --space;
            }

            snprintf(debug_action, sizeof(debug_action), "%s", space);
            if (space > arg2) {
                char *label_remainder = arg2;
                size_t label_remainder_length = static_cast<size_t>(space - label_remainder);
                while (
                    label_remainder_length > 0
                    && isspace((unsigned char)label_remainder[label_remainder_length - 1])
                ) {
                    --label_remainder_length;
                }

                char remainder[64];
                if (label_remainder_length >= sizeof(remainder)) {
                    label_remainder_length = sizeof(remainder) - 1;
                }
                memcpy(remainder, label_remainder, label_remainder_length);
                remainder[label_remainder_length] = '\0';

                if (remainder[0] != '\0') {
                    size_t label_length = strlen(label);
                    if (label_length + 1 + label_remainder_length < sizeof(label)) {
                        snprintf(label + label_length, sizeof(label) - label_length, " %s", remainder);
                    }
                }
            }
        }

        bool debug_value;
        if (strcmp(debug_action, "on") == 0) {
            debug_value = true;
        } else if (strcmp(debug_action, "off") == 0) {
            debug_value = false;
        } else {
            Serial_println("Usage: setdebugbehaviour <label> <on|off>");
            return true;
        }

        DeviceBehaviourUltimateBase* b = behaviour_manager->find_behaviour_for_label(label);
        if (b == nullptr) {
            Serial_printf("No behaviour found with label '%s'\n", label);
            return true;
        }

        b->debug = debug_value;
        Serial_printf("Set debug output for behaviour '%s' to %s\n", label, debug_value ? "enabled" : "disabled");
        return true;
    } else if (strcmp(command, "list") == 0) {
        // list files and filesize on SD card in given project folder
        // recurse into folders if possible (up to 2 levels deep?) and print files with relative path from project folder
        if (arg1[0] == '\0') {
            Serial_println("Usage: list <project_number>");
            return true;
        }
        int project_number = atoi(arg1);
        if (project_number < 0) {
            Serial_printf("Invalid project number: %i\n", project_number);
            return true;
        }
        char path[MAX_FILEPATH];
        snprintf(path, MAX_FILEPATH, "project%i", project_number);
        Serial_printf("Files in %s:\n", path);

        uint32_t total_size = list_files_in_directory(path, 2, 0);

        Serial_printf("Total storage used in project %i: %lu bytes\n", project_number, total_size);

        return true;
    } else if (strcmp(command, "set") == 0) {
        // switch to project number or scene number
        if (arg1[0] == '\0' || arg2[0] == '\0') {
            Serial_println("Usage: set <project|snapshot> <number>");
            return true;
        }
        int number = atoi(arg2);
        if (strcmp(arg1, "project") == 0) {
            if (number < 0) {
                Serial_printf("Invalid project number: %i\n", number);
                return true;
            }
            project->loadProjectNumber(number);
            Serial_printf("Current project set to %i\n", number);
            return true;
        } else if (is_snapshot_type(arg1)) {
            if (number < 0 || number >= NUM_SCENE_SLOTS_PER_PROJECT) {
                Serial_printf("Invalid snapshot number: %i\n", number);
                return true;
            }
            project->selected_scene_number = number;
            Serial_printf("Selected snapshot set to %i\n", number);
            return true;
        } else {
            Serial_printf("Unknown type: %s\n", arg1);
            return true;
        }
    } else if (strcmp(command, "show") == 0) {
        if (arg1[0] == '\0') {
            Serial_println("Usage: show <type> <slot_number>");
            return true;
        }
        char *filename = nullptr;

        if (is_snapshot_type(arg1)) {
            if (arg2[0] == '\0') {
            Serial_println("Usage: show snapshot <slot_number> (using currently selected slot if slot_number not provided)");
                // show current scene
                sprintf(arg2, "%i", project->selected_scene_number); // default to slot 0 if no slot number provided
                return false;
            }

            int desired_scene_number = atoi(arg2);
            if (desired_scene_number < 0 || desired_scene_number >= NUM_SCENE_SLOTS_PER_PROJECT) {
                Serial_printf("Invalid slot number: %i\n", desired_scene_number);
                return true;
            }
            if (project->is_selected_scene_number_empty(desired_scene_number)) {
                Serial_printf("No snapshot file found for slot %i\n", desired_scene_number);
                return true;
            }
            // read the appropriate file from disc and output its contents to serial
            filename = storage::get_scene_filename(project->current_project_number, desired_scene_number);
        } else if (strcmp(arg1, "proj") == 0) {
            // show specified project settings

            if (arg2[0] == '\0') {
                Serial_println("Usage: show proj <project_number>");
                return false;
            }

            int desired_project_number = atoi(arg2);
            if (desired_project_number < 0) {
                Serial_printf("Invalid project number: %i\n", desired_project_number);
                return true;
            }
            
            filename = storage::get_project_settings_filename(desired_project_number);
        } else if (strcmp(arg1, "system") == 0) {
            // show system settings
            filename = storage::get_system_settings_filename();
        } else if (strcmp(arg1, "loop") == 0) {
            // show loop settings
            if (arg2[0] == '\0') {
                Serial_println("Usage: show loop <project_number> <recording_number>");
                return true;
            }
            int recording_number = atoi(arg2);
            if (recording_number < 0) {
                Serial_printf("Invalid recording number: %i\n", recording_number);
                return true;
            }
            filename = (char*)midi_looper.get_loop_filename(project->current_project_number, recording_number);
        } else {
            Serial_printf("Unknown type: %s\n", arg1);
            return true;
        }

        if (filename == nullptr) {
            Serial_println("Unknown file to show. Usage: show <type> <filename>");
            return true;
        } 

        Serial.printf("------- Contents of %s: -------\n", filename);
        if (!SD.exists(filename) ) {
            Serial_printf("File %s does not exist!\n", filename);
            return true;
        }

        File file = SD.open(filename, FILE_READ);
        if (!file) {
            Serial_printf("Error opening file %s\n", filename);
            return true;
        }
        while (file.available()) {
            Serial.write(file.read());
        }
        Serial.printf("\n------- End of %s -------\n", filename);
        file.close();

        return true;

    } else if (strcmp(command, "load") == 0) {
        // load a scene, project, etc from a file on the SD card. Usage: load <type> <filename>
        if (arg1[0] == '\0' || arg2[0] == '\0') {
            Serial_println("Usage: load <type> <filename>");
            return true;
        }
        if (strcmp(arg1, "proj") == 0) {
            // load project settings from the specified file
            if (arg2[0] == '\0') {
                Serial_println("Usage: load proj <filename>");
                return true;
            }
            int project_number = atoi(arg2);
            if (project_number < 0) {
                Serial_printf("Invalid project number: %i\n", project_number);
                return true;
            }
            Serial_printf("Loading project settings from file %i...\n", project_number);
            project->load_project_settings(project_number);

            return true;
        } else if (is_snapshot_type(arg1)) {
            if (arg2[0] == '\0') {
                Serial_println("Usage: load snapshot <slot>");
                return true;
            }
            Serial_printf("Loading snapshot from slot %s...\n", arg2);

            int desired_scene_number = atoi(arg2);
            if (desired_scene_number < 0 || desired_scene_number >= NUM_SCENE_SLOTS_PER_PROJECT) {
                Serial_printf("Invalid slot number: %i\n", desired_scene_number);
                return true;
            }
            if (project->is_selected_scene_number_empty(desired_scene_number)) {
                Serial_printf("No snapshot file found for slot %i\n", desired_scene_number);
                return true;
            }

            Serial_printf("Loading snapshot from slot %i...\n", desired_scene_number);
            project->load_scene(desired_scene_number, pass_debug);

            return true;
        } else if (strcmp(arg1, "system") == 0) {
            Serial_printf("Loading system settings from file %s...\n", arg2);
            load_system_settings();
            return true;
        } else {
            Serial_printf("Unknown type: %s\n", arg1);
            return true;
        }
    } else if (strcmp(command, "save") == 0) {
        // save a scene, project, etc to a file on the SD card. Usage: save <type> <filename>
        if (arg1[0] == '\0' || arg2[0] == '\0') {
            Serial_println("Usage: save <type> <filename>");
            return true;
        }
        if (strcmp(arg1, "proj") == 0) {
            if (arg2[0] == '\0') {
                // save current project settings to the specified file
                Serial_printf("Saving project settings to file %s...\n", arg2);
                project->save_project_settings();
                return true;
            } else {
                int desired_project_number = atoi(arg2);
                if (desired_project_number < 0) {
                    Serial_printf("Invalid project number: %i\n", desired_project_number);
                    return true;
                }
                Serial_printf("Saving project settings to slot %i...\n", desired_project_number);
                project->save_project_settings(desired_project_number);
                return true;
            }
        } else if (is_snapshot_type(arg1)) {
            if (arg2[0] == '\0') {
            Serial_printf("Saving current snapshot...\n");
                project->save_scene();
                return true;
            } else {
                int desired_scene_number = atoi(arg2);
                if (desired_scene_number < 0 || desired_scene_number >= NUM_SCENE_SLOTS_PER_PROJECT) {
                    Serial_printf("Invalid slot number: %i\n", desired_scene_number);
                    return true;
                }
                Serial_printf("Saving snapshot to slot %i...\n", desired_scene_number);
                if (!project->save_scene(desired_scene_number)) {
                    Serial_printf("Error saving snapshot to slot %i\n", desired_scene_number);
                } else {
                    Serial_printf("Saved snapshot to slot %i\n", desired_scene_number);
                }
                return true;
            }
        } else if (strcmp(arg1, "system") == 0) {
            if (arg2[0] == '\0') {
                // save current system settings to the specified file
                Serial_printf("Saving system settings to file %s...\n", arg2);
                save_system_settings();
                return true;
            } else {
                Serial_println("System settings can only be saved to the default system settings file. Usage: save system");
                return true;
            }
        } else {
            Serial_printf("Unknown type: %s\n", arg1);
            return true;
        }
    } else if (strcmp(command, "loadline") == 0) {
        // load a line from serial input as if it were a line from a file, for testing parsing of 
        // scene files without needing to write to the SD card. Usage: loadline <line_contents>
        if (arg1[0] == '\0') {
            Serial_println("Usage: loadline <type> <line_contents>");
            return true;
        }
        char line_buffer[512];
        if (arg2[0] == '\0') {
            Serial_println("Usage: loadline <type> <line_contents>");
            return true;
        }

        snprintf(line_buffer, sizeof(line_buffer), "%s", arg2);
        sl_scope_t scope = 0;
        if (is_snapshot_type(arg1)) {
            Serial_printf("Parsing line as snapshot line: '%s'\n", line_buffer);
            scope = SL_SCOPE_SCENE;
            Serial_println("Done.");
        } else if (strcmp(arg1, "project") == 0) {
            // load a line of text as if it were a line from a project settings file, and output the result of parsing it
            Serial_printf("Parsing line as project settings line: '%s'\n", line_buffer);
            scope = SL_SCOPE_PROJECT;
            Serial_println("Done.");
        } else if (strcmp(arg1, "system") == 0) {
            // load a line of text as if it were a line from a system settings file, and output the result of parsing it
            Serial_printf("Parsing line as system settings line: '%s'\n", line_buffer);
            scope = SL_SCOPE_SYSTEM;
            Serial_println("Done.");
        } else {
            Serial_printf("Unknown type: %s\n", arg1);
        }

        // attempt to load the line via the saveloadlib tree
        bool result = sl_parse_line_buffer(line_buffer, scope);
        Serial_printf("Result of parsing line: %s\n", result ? "success" : "failure");
        
        return true;
    } else if (strcmp(command, "listplaylists") == 0) {
        Serial_println("Playlist entries:");
        for (int i = 0; i < NUM_PLAYLIST_SLOTS; i++) {
            playlist_entry_t &e = arranger->playlist.entries[i];
            Serial_printf("  Slot %i: Section %i %s\t, Repeats %i, Max Bars %i\n", i, e.section, get_section_name(e.section), e.repeats, e.max_bars);
        }
        return true;
    } else if (strcmp(command, "listsections") == 0) {
        Serial_println("Song sections:");
        for (int i = 0; i < NUM_SONG_SECTIONS; i++) {
            song_section_t &s = arranger->song_sections[i];
            Serial_printf("  Section %i: Label '%s',\t Length=%i, Bars-per-phrase=%i, Time Signature=%i/%i\n", 
                i, get_section_name(i), s.length, s.bars_per_phrase, s.time_signature.numerator, s.time_signature.denominator
            );
            for (int j = 0; j < CHORDS_PER_SECTION ; j++) {
                chord_identity_t &c = s.grid[j];
                Serial_printf(
                    "\tChord %i: Degree %i, Type %i %s, Inversion %i\n", 
                    j, 
                    c.degree, 
                    c.type, 
                    chords[c.type].label, 
                    c.inversion
                );
            }
            Serial_println("--");
        }
        return true;
    } else if (strcmp(command, "showtree") == 0) {
        // output the current settings tree as a text dump to the serial console, for debugging
        // usage: showtree [scopemask]

        uint8_t scopemask = 0xFF; // default to showing all scopes
        if (arg1[0] != '\0') {
            // if argument doesn't start with a number, assume SL_SCOPE_SCENE, SL_SCOPE_PROJECT,
            // and parse using sl_scope_from_string, otherwise parse as number
            if (isdigit((unsigned char)arg1[0])) {
                scopemask = (uint8_t)strtoul(arg1, nullptr, 0);
            } else {
                scopemask = sl_scope_from_string(arg1);
            }
        }
        Serial_printf("Dumping settings tree (to depth 8 with scopemask=0x%02X aka %s):\n", scopemask, sl_scope_to_string(scopemask));
        if (settings_root) {
            sl_print_tree_to_print(settings_root, Serial, 8, scopemask);
        } else {
            Serial_println("No settings root found!");
        }

        // output available scopes
        Serial_print("Available scopes:\t");
        for (size_t i = 0 ; i < SL_SCOPE_ENTRY_COUNT ; i++) {
            Serial_printf("  %s (0x%02X)\t", sl_scope_to_string(1 << i), 1 << i);
        }
        Serial_println();

        SL_TreeCounts counts = sl_count_tree(settings_root);
        Serial_printf(
            "There are %i settings and %i host nodes in the tree, occupying %i bytes (averaging %i bytes per setting).\n", 
            counts.settings, 
            counts.nodes, 
            counts.bytes,
            counts.settings > 0 ? counts.bytes / counts.settings : 0
        );
        return true;
    } else if (strcmp(command, "info") == 0) {
        Serial_println("Tyrell Corp Nexus6 USB Teensy Clocker");
        Serial_println("Build date: " __DATE__ " " __TIME__);
        Serial_println("Git commit: " COMMIT_INFO);
        Serial_println("Build env: " ENV_NAME);
        Serial_printf("RTC datetime: %04i-%02i-%02i %02i:%02i:%02i\n", year(), month(), day(), hour(), minute(), second());
        return true;
#if defined(USE_UCLOCK) && defined(UCLOCK_ENABLE_TRACE)
    } else if (strcmp(command, "uclocktrace") == 0) {
        if (strcmp(arg1, "on") == 0) {
            uclock_trace_output_enabled = true;
            Serial_println("uClock trace output enabled");
        } else if (strcmp(arg1, "off") == 0) {
            uclock_trace_output_enabled = false;
            Serial_println("uClock trace output disabled");
        } else if (strcmp(arg1, "clear") == 0) {
            uClock.clearTrace();
            Serial_println("uClock trace cleared");
        } else if (strcmp(arg1, "status") == 0) {
            ExternalClockDiagnostics clock_diagnostics = get_external_clock_diagnostics();
            Serial_printf("uClock trace output: %s, frozen: %s, dropped records: %lu, external: %s, budget: %u, pulse age: %luus, accepted interval: %luus\n",
                          uclock_trace_output_enabled ? "on" : "off",
                          uClock.isTraceFrozen() ? "yes" : "no",
                          (unsigned long)uClock.getTraceDroppedCount(),
                          uClock.isExternalClockStalled() ? "waiting" : "active",
                          (unsigned int)uClock.getExternalTicksRemaining(),
                          (unsigned long)uClock.getExternalClockPulseAge(),
                          (unsigned long)uClock.getLastAcceptedExternalInterval());
            Serial_printf("External clocks: source=%u, input PPQN=%u, received=%lu, expected=%lu, delivered=%lu, outstanding=%ld, rejected=%lu, overflow=%lu\n",
                          (unsigned int)clock_diagnostics.source,
                          (unsigned int)clock_diagnostics.input_ppqn,
                          (unsigned long)clock_diagnostics.received_pulses,
                          (unsigned long)clock_diagnostics.expected_sync_ticks,
                          (unsigned long)clock_diagnostics.delivered_sync_ticks,
                          (long)clock_diagnostics.expected_sync_ticks - (long)clock_diagnostics.delivered_sync_ticks,
                          (unsigned long)clock_diagnostics.rejected_pulses,
                          (unsigned long)clock_diagnostics.adapter_overflow);
            Serial_printf("Internal tap slew: correction=%ldus, remaining ticks=%u\n",
                          (long)uClock.getInternalPhaseCorrectionUs(),
                          (unsigned int)uClock.getInternalPhaseSlewTicksRemaining());
        } else {
            Serial_println("Usage: uclocktrace <on|off|clear|status>");
        }
        return true;
#endif
#if defined(ENABLE_CV_INPUT) || defined(ENABLE_CV_OUTPUT)
    } else if (strcmp(command, "i2cscan") == 0) {
        parameter_manager->scan_i2c_bus(&Wire);
        return true;
    } else if (strcmp(command, "i2creset") == 0) {
        reset_i2c_bus();
        return true;
#endif
#ifdef ENABLE_CV_INPUT
    } else if (strcmp(command, "cvread") == 0) {
        const int samples = arg1[0] != '\0' ? atoi(arg1) : 5;
        const int interval_ms = arg2[0] != '\0' ? atoi(arg2) : 20;
        report_cv_input_readings(constrain(samples, 1, 100), constrain(interval_ms, 0, 1000));
        return true;
#endif
#ifdef ENABLE_CV_OUTPUT
    } else if (strcmp(command, "cvstrobe") == 0) {
        const int passes = arg1[0] != '\0' ? atoi(arg1) : 5;
        Serial_println("Strobing CV outputs..");
        strobe_cv_outputs(constrain(passes, 1, 20));
        Serial_println("CV output strobe done.");
        return true;
#endif
    } else if (strcmp(command, "help") == 0) {
        Serial_println("Available commands:");
        Serial_println("  == info/status ==");
        Serial_println("    info - show build info");
        Serial_println("    free_ram - Check available RAM");
        Serial_println("    ping - Check if the device is responsive");
        Serial_println("    status - Get the current status of the device");
        Serial_println("    reset - Reset the device");
        Serial_println("    FLASH - reset in bootloader/ready-to-flash mode");
        Serial_println("    help - Show this help message");
#ifdef ENABLE_SESSION
        Serial_println("  == session commands ==");
        Serial_println("    session status - Show Session targets, lanes, clips and queued actions");
        Serial_println("    session focus <scene 1-10> <lane 1-8> - Set Session focus");
        Serial_println("    session lane <1-8> <normal|solo|mute> - Set lane performance mode");
        Serial_println("    session quantize <none|8|4|2|1|1/4|1/8|1/16> - Set quantize mode");
        Serial_println("    session capture [scene lane] - Queue Session capture");
        Serial_println("    session launch [scene lane] - Queue clip launch");
        Serial_println("    session stop [lane] - Queue lane stop");
#endif
        Serial_println("  == saveload/file commands ==");
        Serial_println("    showtree [scopemask] - Show the current settings tree (optional scopemask, outputs to depth 8)");
        Serial_println("    list <project_number> - List files on the SD card for the given project");
        Serial_println("    set project/snapshot <number> - Set the current project or snapshot number (scene remains an alias)");
        Serial_println("    show <snapshot|proj|system|loop> [number] - Show a snapshot, project, system settings, or loop file");
        Serial_println("    save <snapshot|proj> [number] - Save snapshot or project settings to a slot");
        Serial_println("    load <snapshot|proj> <number> - Load a snapshot or project settings from a slot");
        Serial_println("    loadline - Load a line of text as if it were from a snapshot file (for testing parsing)");
        Serial_println("  == Playlist and Song section commmands ==");
        Serial_println("    listplaylists - List all playlist entries with their section, repeats, and max bars");
        Serial_println("    listsections - List all song sections with their labels, number of chords, length, bars, time signatures, and chords.");
        Serial_println("  == behaviour testing commands ==");
        Serial_println("    listbehaviours - List all behaviours with their labels and types");
        Serial_println("    playnote <behaviour_label> <note_number> - Send a Note On message for the given note number to the behaviour with the given label");
        Serial_println("    stopnote <behaviour_label> <note_number> - Send a Note Off message for the given note number to the behaviour with the given label");
        Serial_println("    setdebugbehaviour <behaviour_label> <on|off> - Enable or disable debug output for the behaviour with the given label");
        Serial_println("  == hardware testing commands ==");
        #if defined(ENABLE_CV_INPUT) || defined(ENABLE_CV_OUTPUT)
            Serial_println("    i2cscan - Scan the whole I2C bus, annotating CV input/output addresses");
            Serial_println("    i2creset - Reinitialise the I2C bus, re-send CV outputs and re-probe CV devices");
        #endif
        #ifdef ENABLE_CV_INPUT
            Serial_println("    cvread [samples] [interval_ms] - Take fresh readings from every CV input (default 5 samples, 20ms)");
        #endif
        #ifdef ENABLE_CV_OUTPUT
            Serial_println("    cvstrobe [passes] - Sweep each CV output between min and max voltage, then restore (default 5 passes)");
        #endif
        Serial_println("    gate <bank> <gate> <on|off|pulse> - Directly exercise a gate bank output");
        Serial_printf ("    dintest <1-%i|all> [channel] - Send note 60 + 24 clocks directly to DIN MIDI output(s), one port at a time\n", NUM_MIDI_OUTS);
        Serial_println("  == debug/crashlog commands ==");
        Serial_printf ("     debug on/off - Enable or disable debug output (currently %s)\n", pass_debug ? "on" : "off");
        Serial_println("    notes list|status|on [src|-1] [tgt|-1]|off|clear|dump|held [src|-1] [tgt|-1]|owner <label>");
        Serial_println("    crashlog - Dump the crash report log (if any)");
        Serial_println("    clearcrashlog - Clear the crash report log (if any)");
        Serial_println("  == clock debugging commands ==");
        Serial_println("    debug-state <lock|shuffle0|shuffle1|simples1|all> - Set the clock to a particular debug state");
        Serial_println("  == USB debugging commands ==");
        Serial_println("    usb_debug - Show the current USB host diagnostic information");
        Serial_println("    usb_debug_clearerror - Clear the retained USB host error");
        Serial_println("    usb_debug_clearlog - Clear the retained USB host log");
        Serial_println("    usb_debug_test - Run the USB host diagnostic test (requires hub connection)");
        #if defined(USE_UCLOCK) && defined(UCLOCK_ENABLE_TRACE)
            Serial_println("    uclocktrace <on|off|clear|status> - Control structured uClock trace output");
        #endif
        return true;
    } else if (strcmp(command, "debug-state") == 0) {
        // Shortcuts to get into a particular state for debugging purposes
        // lock the CHH Euclidian sequencer
        if (strcmp(arg1, "lock") == 0) {
            debug_euclidian_lock();
        } else if (strcmp(arg1, "shuffle0") == 0) {
            debug_euclidian_shuffle(0);
        } else if (strcmp(arg1, "shuffle1") == 0) {
            debug_euclidian_shuffle(1);
        } else if (strcmp(arg1, "simples1") == 0) {
            debug_euclidian_simples();
        } else if (strcmp(arg1, "all") ==0) {
            debug_euclidian_lock();
            debug_euclidian_shuffle(0);
            debug_euclidian_shuffle(1);
            debug_euclidian_simples();
        }
        return true;
    } else if (strcmp(command, "restart-internal") == 0) {
        // so we wanna switch to internal clock, stop, and start..
        change_clock_mode(ClockMode::CLOCK_INTERNAL);
        clock_stop();
        clock_start();
        return true;
    } else if (strcmp(command, "tempo") == 0) {
        // Additional debug-euclidian commands can be handled here
        if (arg1 != nullptr) {
            int new_tempo = atoi(arg1);
            if (new_tempo > 0) {
                set_bpm(new_tempo); // Replace with actual function to set tempo
                Serial_printf("Tempo set to %d\n", new_tempo);
            } else {
                Serial_println("Invalid tempo value");
            }
        }
    }
    return false;
}

void update_serial() {

    if (Serial && !serial_connected) {
        Serial_println("[[[[[ Welcome to Intex Systems (help for help) ]]]]]");
        serial_connected = true;
    }

    // read data from serial connection, wait for a new line, and process buffer as a command

    while (Serial.available() > 0) {
        char in_char = Serial.read();
        //Serial.printf("Received char: %c\n", in_char); // debug print each received character
        if (in_char == '\n') {
            serial_buffer[serial_buffer_index] = '\0'; // null-terminate the string
            // process the command in serial_buffer
            //Serial.printf("Received command: %s\n", serial_buffer);
            serial_buffer_index = 0; // reset buffer index for next command

            if (!execute_command(serial_buffer)) {
                Serial_printf("Unknown command: %s\n", serial_buffer);
            }
        } else if (serial_buffer_index < sizeof(serial_buffer) - 1) {
            serial_buffer[serial_buffer_index++] = in_char; // add char to buffer
        } else {
            // buffer overflow, reset index and ignore input
            Serial_println("Serial buffer overflow, command too long!");
            serial_buffer_index = 0;
        }
    }
}