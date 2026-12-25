#pragma once

// "PC MIDI": MIDI clock and configurable CCs out to the computer over usbMIDI (cable 0).
// Notes to and from the computer go through the matrix's "PC : Host" targets and
// "PC USB" sources instead; this behaviour only adds what those don't cover.

#include <Arduino.h>

#include "Config.h"

#ifdef ENABLE_PC_MIDI_BEHAVIOUR

#include "behaviours/behaviour_clocked.h"

#ifndef PC_MIDI_NUM_CC_OUTPUTS
    #define PC_MIDI_NUM_CC_OUTPUTS 8
#endif
#ifndef PC_MIDI_FIRST_DEFAULT_CC
    #define PC_MIDI_FIRST_DEFAULT_CC 20     // CC 1..8 default to CC 20..27, which are undefined in the MIDI spec
#endif

class VirtualBehaviour_PCMIDI : public DividedClockedBehaviour {
    public:
        static const uint8_t cable = 0;

        VirtualBehaviour_PCMIDI() : DeviceBehaviourUltimateBase() {
            set_path_segment("pcmidi");
            #ifndef DESKTOP_SIM
                // don't surprise a DAW with clock it didn't ask for; the sim sends it by default for the demo
                this->setClockEnabled(false);
            #endif
        }

        virtual const char *get_label() override {
            return "PC MIDI";
        }
        virtual int getType() override {
            return BehaviourType::virt;
        }
        virtual bool is_connected() override {
            return true;
        }

        virtual void actualSendControlChange(uint8_t number, uint8_t value, uint8_t channel) override {
            usbMIDI.sendControlChange(number, value, channel, cable);
        }
        virtual void actualSendRealTime(uint8_t message) override {
            usbMIDI.sendRealTime(message, cable);
        }

        virtual ParameterList *initialise_parameters() override;
        virtual void setup_saveable_settings() override;

        #ifdef ENABLE_SCREEN
            virtual MenuItemList *make_menu_items() override;
        #endif
};

extern VirtualBehaviour_PCMIDI *behaviour_pcmidi;

#endif
