#include "Config.h"
#ifdef ENABLE_BEATSTEP

#include "behaviours/behaviour_beatstep.h"

DeviceBehaviour_Beatstep    *behaviour_beatstep     = new DeviceBehaviour_Beatstep();
#ifdef ENABLE_BEATSTEP_2
    DeviceBehaviour_Beatstep_2  *behaviour_beatstep_2   = new DeviceBehaviour_Beatstep_2();
#endif

void beatstep_handle_note_on(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity) {
    if (behaviour_beatstep!=nullptr) behaviour_beatstep->receive_note_on(inChannel, inNumber, inVelocity);
}

void beatstep_handle_note_off(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity) {
    if (behaviour_beatstep!=nullptr) behaviour_beatstep->receive_note_off(inChannel, inNumber, inVelocity);
}

void beatstep_handle_sysex(const uint8_t *data, uint16_t length, bool complete) {
    #ifdef ENABLE_BEATSTEP_SYSEX
        if (behaviour_beatstep!=nullptr) behaviour_beatstep->handle_sysex(data, length, complete);
    #endif
}

void beatstep_handle_control_change(uint8_t inChannel, uint8_t inNumber, uint8_t inValue) {
    if (behaviour_beatstep!=nullptr) behaviour_beatstep->receive_control_change(inChannel, inNumber, inValue);
}

#ifdef ENABLE_BEATSTEP_2
    void beatstep_2_handle_note_on(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity) {
        if (behaviour_beatstep_2!=nullptr) behaviour_beatstep_2->receive_note_on(inChannel, inNumber, inVelocity);
    }

    void beatstep_2_handle_note_off(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity) {
        if (behaviour_beatstep_2!=nullptr) behaviour_beatstep_2->receive_note_off(inChannel, inNumber, inVelocity);
    }

    void beatstep_2_handle_sysex(const uint8_t *data, uint16_t length, bool complete) {
        #ifdef ENABLE_BEATSTEP_SYSEX
            if (behaviour_beatstep_2!=nullptr) behaviour_beatstep_2->handle_sysex(data, length, complete);
        #endif
    }

    void beatstep_2_handle_control_change(uint8_t inChannel, uint8_t inNumber, uint8_t inValue) {
        if (behaviour_beatstep_2!=nullptr) behaviour_beatstep_2->receive_control_change(inChannel, inNumber, inValue);
    }
#endif

#ifdef ENABLE_BEATSTEP_SYSEX
    #include "midi_helpers.h"

    // sequencer parameters, as firmware 1.2.0.3 handles them (docs/BEATSTEP_PATCHED_FIRMWARE.md)
    static const char *beatstep_seq_param_name(uint8_t param) {
        switch (param) {
            case 0:
                return "channel";
            case BEATSTEP_TRANSPOSE:
                return "transpose";
            case 3:
                return "scale";
            case BEATSTEP_DIRECTION:
                return "direction";
            case BEATSTEP_STEP_SIZE:
                return "step size";
            case BEATSTEP_PATTERN_LENGTH:
                return "length";
            case BEATSTEP_SWING:
                return "swing";
            case BEATSTEP_GATE:
                return "gate";
            case BEATSTEP_LEGATO:
                return "legato";
            case 10:
                return "packed (a)";
            case 11:
                return "packed (b)";
            case 12:
                return "channel type";
        }
        return nullptr; // 1 is ignored by the firmware
    }

    void DeviceBehaviour_Beatstep::print_console_help() {
        Serial_println("    beatstep - show the BeatStep's firmware version, settings and pattern as last reported");
        Serial_println("    beatstep resync - start the firmware handshake again (the BeatStep then re-sends everything)");
        Serial_println("    beatstep jump <step 1-16> - move the playhead to a step, on the next clock (needs patch v6, and the BeatStep playing)");
        Serial_println("    beatstep rotate <n> - rotate the pattern n steps, + right, - left (needs patch v9)");
        Serial_println("    beatstep rotation <n> - rotate the pattern to n steps right of home, 0 = home (needs patch v9)");
        Serial_println("    beatstep window <step 1-16> - play from this step for the pattern length (needs patch v9)");
        Serial_println("    beatstep mode <0-2> - step size / length changes: 0 restart, 1 phase lock, 2 keep step (needs patch v10)");
        Serial_println("    beatstep changeon <0-5> - apply them at: 0 end of step, 1 beat, 2 bar, 3 end of pattern, 4 = 4 bars, 5 = 8 bars (needs patch v10)");
        Serial_println("    beatstep barsync - the next clock is the first beat of a bar; best sent just before one (needs patch v10)");
    }

    void DeviceBehaviour_Beatstep::print_rotate_not_sent() {
        Serial_printf(
            "%s: not sent, needs patched firmware v%i (link: %s)\n",
            this->get_label(),
            BEATSTEP_PATCH_VERSION_ROTATE,
            this->get_link_status()
        );
    }

    // inspecting and debugging; 'rotate', 'rotation' and 'window' change the pattern
    bool DeviceBehaviour_Beatstep::execute_console_command(const char *subcommand, const char *arguments) {
        if (strcmp(subcommand, "resync") == 0) {
            this->link_reset();
            Serial_printf("%s: handshake restarted\n", this->get_label());
            return true;
        }
        if (strcmp(subcommand, "jump") == 0) {
            const int step_number = atoi(arguments);
            if (step_number < 1 || step_number > BEATSTEP_NUM_STEPS) {
                Serial_println("Usage: beatstep jump <step 1-16>");
                return true;
            }
            if (this->set_playhead(step_number - 1))
                Serial_printf("%s: playhead sent to step %i\n", this->get_label(), step_number);
            else
                Serial_printf("%s: not sent, needs patched firmware v%i (link: %s)\n", this->get_label(), BEATSTEP_PATCH_VERSION_PLAYHEAD, this->get_link_status());
            return true;
        }
        if (strcmp(subcommand, "rotate") == 0) {
            const int steps = atoi(arguments);
            if (
                steps == 0
                || steps > BEATSTEP_ROTATE_BY_MAXIMUM
                || steps < -BEATSTEP_ROTATE_BY_MAXIMUM
            ) {
                Serial_println("Usage: beatstep rotate <n>, n = 1 to 63 (right) or -1 to -63 (left)");
                return true;
            }
            if (this->rotate_by(steps))
                Serial_printf("%s: rotate by %i sent\n", this->get_label(), steps);
            else
                this->print_rotate_not_sent();
            return true;
        }
        if (strcmp(subcommand, "rotation") == 0) {
            if (arguments[0] < '0' || arguments[0] > '9') {
                Serial_println("Usage: beatstep rotation <n>, n = 0 (home) to 127, wrapped to the pattern length");
                return true;
            }
            const int steps = atoi(arguments);
            if (this->set_rotation(steps))
                Serial_printf("%s: rotation set to %i\n", this->get_label(), this->rotation);
            else
                this->print_rotate_not_sent();
            return true;
        }
        if (strcmp(subcommand, "mode") == 0) {
            const int mode = atoi(arguments);
            if (
                arguments[0] < '0'
                || arguments[0] > '9'
                || mode > BEATSTEP_CHANGE_MODE_MAXIMUM
            ) {
                Serial_println("Usage: beatstep mode <0-2>, 0 restart, 1 phase lock, 2 keep step");
                return true;
            }
            this->set_change_mode(mode);
            if (this->supports_phase_lock())
                Serial_printf("%s: change mode %i sent\n", this->get_label(), mode);
            else
                Serial_printf("%s: change mode %i kept; it's sent once patch v10 is connected\n", this->get_label(), mode);
            return true;
        }
        if (strcmp(subcommand, "changeon") == 0) {
            const int timing = atoi(arguments);
            if (
                arguments[0] < '0'
                || arguments[0] > '9'
                || timing > BEATSTEP_CHANGE_TIMING_MAXIMUM
            ) {
                Serial_println("Usage: beatstep changeon <0-5>, 0 end of step, 1 beat, 2 bar, 3 end of pattern, 4 = 4 bars, 5 = 8 bars");
                return true;
            }
            this->set_change_timing(timing);
            if (this->supports_phase_lock())
                Serial_printf("%s: change timing %i sent\n", this->get_label(), timing);
            else
                Serial_printf("%s: change timing %i kept; it's sent once patch v10 is connected\n", this->get_label(), timing);
            return true;
        }
        if (strcmp(subcommand, "barsync") == 0) {
            if (this->send_bar_sync())
                Serial_printf("%s: bar sync sent\n", this->get_label());
            else
                Serial_printf("%s: not sent, needs patched firmware v%i\n", this->get_label(), BEATSTEP_PATCH_VERSION_PHASE_LOCK);
            return true;
        }
        if (strcmp(subcommand, "window") == 0) {
            const int step_number = atoi(arguments);
            if (step_number < 1 || step_number > BEATSTEP_NUM_STEPS) {
                Serial_println("Usage: beatstep window <step 1-16>");
                return true;
            }
            if (this->set_window_start(step_number - 1))
                Serial_printf("%s: window starts at step %i\n", this->get_label(), step_number);
            else
                this->print_rotate_not_sent();
            return true;
        }
        if (subcommand[0] != '\0') {
            this->print_console_help();
            return true;
        }

        Serial_printf(
            "%s: %s, link: %s, %lu reports received\n",
            this->get_label(),
            this->is_connected() ? "connected" : "not connected",
            this->get_link_status(),
            (unsigned long)this->state_changes
        );
        if (!this->is_patched_firmware()) return true;

        // patch v6 and later; -1 = not reported
        Serial_printf(
            "  memory %i, playing %i, external clock %i, playhead %i, sounding step %i (counted from 0; kept while stopped; sounding step needs v8)\n",
            this->loaded_memory,
            this->transport_playing,
            this->sync_external,
            this->playhead,
            this->sounding_step
        );
        // patch v9 and later
        Serial_printf(
            "  rotation %i, window start %i (counted from 0; need v9)\n",
            this->rotation,
            this->window_start
        );
        // patch v10 and later
        Serial_printf(
            "  change mode %i, change on %i, change queued %i (need v10)\n",
            this->change_mode,
            this->change_timing,
            this->change_pending
        );

        Serial_println("  settings (raw values, -1 = not reported yet):");
        for (uint8_t param = 0 ; param < BEATSTEP_NUM_SEQ_PARAMS ; param++) {
            const char *name = beatstep_seq_param_name(param);
            if (name == nullptr) continue;

            Serial_printf("    %2u %-12s %i\n", (unsigned)param, name, this->seq_param[param]);
        }

        Serial_print("  step");
        for (uint8_t step = 0 ; step < BEATSTEP_NUM_STEPS ; step++)
            Serial_printf(" %-3u", (unsigned)(step + 1));
        Serial_println("");

        Serial_print("  note");
        for (uint8_t step = 0 ; step < BEATSTEP_NUM_STEPS ; step++)
            Serial_printf(" %-3s", get_note_name_c(this->get_step_note(step)));
        Serial_println("");

        // x = on, . = off, ? = not reported yet
        Serial_print("  on  ");
        for (uint8_t step = 0 ; step < BEATSTEP_NUM_STEPS ; step++) {
            const int8_t on = this->get_step_on(step);
            const char *symbol = "?";
            if (on > 0)
                symbol = "x";
            else if (on == 0)
                symbol = ".";
            Serial_printf(" %-3s", symbol);
        }
        Serial_println("");

        return true;
    }
#endif


#ifdef ENABLE_SCREEN
    #include "mymenu/menu_looper.h"

    #include "submenuitem_bar.h"
    #include "menuitems_lambda.h"
    #include "menuitems_lambda_selector.h"
    #include "menuitems_object_selector.h"
    #include "menuitems_numbers.h"
    #include "menuitems_object_multitoggle.h"
    #include "mymenu/menuitems_harmony.h"
    #include "mymenu/menu_beatstep_pattern.h"
    #include "mymenu_items/ParameterMenuItems_lowmemory.h"     // add_lowmemory_parameter_controls()

    MenuItemList *DeviceBehaviour_Beatstep::make_menu_items_device() {
        // dummy device menuitems
        menuitems->add(new CallbackMenuItem(
            "Firmware link", [=](void) -> const char * { return this->get_link_status(); }
        ));
        menuitems->add(new LambdaActionItem("Re-sync with BeatStep", [=]() -> void { this->link_reset(); } ));
        return this->menuitems;
    }

    FLASHMEM //DeviceBehaviour_Beatstep::make_menu_items() causes a section type conflict with virtual void DeviceBehaviour_Beatstep::setup_callbacks()
    MenuItemList *DeviceBehaviour_Beatstep::make_menu_items() {
        DeviceBehaviourUltimateBase::make_menu_items();

        this->menuitems->add(new HarmonyStatus("Beatstep harmony",   &this->last_note,          &this->current_note));
        #ifdef ENABLE_BEATSTEP_SYSEX
            this->menuitems->add(new BeatstepPatternDisplay("Pattern", this));
        #endif
        DividedClockedBehaviour::make_menu_items();

        #ifdef ENABLE_BEATSTEP_SYSEX
            SubMenuItemBar *pattern_options = new SubMenuItemBar("Pattern options");

            #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                // hold length/step size/direction changes until the phrase ends. with patch v10 the BeatStep times
                // length and step size changes itself ("Changes" below), so this only holds back direction changes
                pattern_options->add(new LambdaToggleControl(
                    "Quantise",
                    [=](bool v) -> void { this->wait_before_changing = v; },
                    [=]() -> bool { return this->wait_before_changing; },
                    nullptr
                ));
            #endif

            pattern_options->add(new LambdaNumberControl<int8_t>(
                "Length",   
                //this, 
                //&DeviceBehaviour_Beatstep::setPatternLength,  &DeviceBehaviour_Beatstep::getPatternLength, 
                [=](int8_t length) -> void { this->setPatternLength(length); },
                [=]() -> int8_t { return this->getPatternLength(); },
                nullptr, BEATSTEP_PATTERN_LENGTH_MINIMUM, BEATSTEP_PATTERN_LENGTH_MAXIMUM, false, false
            ));

            LambdaSelectorControl<int8_t> *step_size = new LambdaSelectorControl<int8_t>(
                "Step Size",        
                [=](int8_t step_size) -> void { this->setStepSize(step_size); },
                [=]() -> int8_t { return this->getStepSize(); }
            );
            step_size->add_available_value(0, "1/4");
            step_size->add_available_value(1, "1/8");
            step_size->add_available_value(2, "1/16");
            step_size->add_available_value(3, "1/32");
            pattern_options->add(step_size);

            LambdaSelectorControl<int8_t> *direction = new LambdaSelectorControl<int8_t>(
                "Direction",        
                [=](int8_t length) -> void { this->setDirection(length); },
                [=]() -> int8_t { return this->getDirection(); }
            );
            direction->add_available_value(0, "Fwd");
            direction->add_available_value(1, "Rev");
            direction->add_available_value(2, "Alt");
            direction->add_available_value(3, "Rnd");
            pattern_options->add(direction);
            menuitems->add(pattern_options);

            // patch v9: rotate and window. neither restarts the pattern, so they can change mid-phrase
            SubMenuItemBar *rotate_options = new SubMenuItemBar("Rotate and window");
            rotate_options->add(new LambdaNumberControl<int8_t>(
                "Rotation",
                [=](int8_t steps) -> void { this->set_rotation(steps); },
                [=]() -> int8_t { return this->get_rotation(); },
                nullptr,
                0,
                BEATSTEP_NUM_STEPS - 1,
                false,
                false
            ));
            rotate_options->add(new LambdaNumberControl<int8_t>(
                "Window start",
                [=](int8_t step_number) -> void { this->set_window_start(step_number - 1); },
                [=]() -> int8_t { return this->get_window_start() + 1; },
                nullptr,
                1,
                BEATSTEP_NUM_STEPS,
                false,
                false
            ));
            menuitems->add(rotate_options);

            // patch v10: how and when the BeatStep applies step size and length changes
            SubMenuItemBar *change_options = new SubMenuItemBar("Changes");
            LambdaSelectorControl<int8_t> *change_mode = new LambdaSelectorControl<int8_t>(
                "Mode",
                [=](int8_t mode) -> void { this->set_change_mode(mode); },
                [=]() -> int8_t { return this->get_change_mode(); }
            );
            change_mode->add_available_value(BEATSTEP_CHANGE_MODE_RESTART,    "Restart");
            change_mode->add_available_value(BEATSTEP_CHANGE_MODE_PHASE_LOCK, "Phase lock");
            change_mode->add_available_value(BEATSTEP_CHANGE_MODE_KEEP_STEP,  "Keep step");
            change_options->add(change_mode);

            LambdaSelectorControl<int8_t> *change_timing = new LambdaSelectorControl<int8_t>(
                "Change on",
                [=](int8_t timing) -> void { this->set_change_timing(timing); },
                [=]() -> int8_t { return this->get_change_timing(); }
            );
            change_timing->add_available_value(BEATSTEP_CHANGE_TIMING_STEP,    "Step");
            change_timing->add_available_value(BEATSTEP_CHANGE_TIMING_BEAT,    "Beat");
            change_timing->add_available_value(BEATSTEP_CHANGE_TIMING_BAR,     "Bar");
            change_timing->add_available_value(BEATSTEP_CHANGE_TIMING_PATTERN, "Pattern");
            change_timing->add_available_value(BEATSTEP_CHANGE_TIMING_4_BARS,  "4 bars");
            change_timing->add_available_value(BEATSTEP_CHANGE_TIMING_8_BARS,  "8 bars");
            change_options->add(change_timing);
            menuitems->add(change_options);

            #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                // indicate that there are queued settings to be sent
                menuitems->add(new CallbackMenuItem(
                    "Queued status", [=](void) -> const char * {
                        if (direction_queued || pattern_length_queued || step_size_queued) {
                            return "Queued changes...";
                        } else {
                            return "[ nothing queued ]";
                        }
                    }
                ));
            #endif

            SubMenuItemBar *note_options = new SubMenuItemBar("Note options");    
            LambdaNumberControl<int8_t> *swing = new LambdaNumberControl<int8_t>(
                "Swing",
                [=](int8_t length) -> void { this->setSwing(length); },
                [=]() -> int8_t { return this->getSwing(); },
                nullptr,
                (int8_t)BEATSTEP_SWING_MINIMUM, 
                (int8_t)BEATSTEP_SWING_MAXIMUM,
                false,
                false
            );
            swing->int_unit = '%';
            note_options->add(swing);

            LambdaNumberControl<int8_t> *gate = new LambdaNumberControl<int8_t>(
                "Gate length", 
                [=](int8_t length) -> void { this->setGate(length); },
                [=]() -> int8_t { return this->getGate(); },
                nullptr,
                (int8_t)BEATSTEP_GATE_MINIMUM, 
                (int8_t)BEATSTEP_GATE_MAXIMUM,
                false,
                false
            );
            gate->int_unit = '%';
            note_options->add(gate);

            //NumberControl<int8_t> *legato = new NumberControl<int8_t>("Legato", &this->legato, 0x00, 0x00, 0x02);
            LambdaSelectorControl<int8_t> *legato = new LambdaSelectorControl<int8_t>(
                "Legato",
                [=](int8_t length) -> void { this->setLegato(length); },
                [=]() -> int8_t { return this->getLegato(); }
            );
            legato->add_available_value(0, "Off");
            legato->add_available_value(1, "On");
            legato->add_available_value(2, "Reset");
            note_options->add(legato);
        
            menuitems->add(note_options);

            // modulation: pick one of the Parameters (Rotation, Window start, Length, Step size, Direction, Swing,
            // Gate), then set its base value, range and modulation slots with the shared controls below
            menuitems->add(new SeparatorMenuItem("Modulation"));
            add_lowmemory_parameter_controls(this->menuitems, "Parameter", this->get_parameters());

        #endif

        // auto-advance isn't here: it is on the project page's multi-select control
        return this->menuitems;
    }
#endif

#endif