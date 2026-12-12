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
    }

    // inspecting and debugging only: nothing here changes the pattern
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

    MenuItemList *DeviceBehaviour_Beatstep::make_menu_items_device() {
        // dummy device menuitems
        menuitems->add(new CallbackMenuItem(
            "Firmware link", [=](void) -> const char * { return this->get_link_status(); }
        ));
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

            // quantise length/step size/direction changes to phrase ends..
            pattern_options->add(new LambdaToggleControl(
                "Quantise",
                [=](bool v) -> void { this->wait_before_changing = v; },
                [=]() -> bool { return this->wait_before_changing; },
                nullptr
            ));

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

            menuitems->add(new LambdaActionItem("Re-sync with BeatStep", [=]() -> void { this->link_reset(); } ));
        #endif

        // auto-advance isn't here: it is on the project page's multi-select control
        return this->menuitems;
    }
#endif

#endif