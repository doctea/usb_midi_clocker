#pragma once

// #include <Arduino.h>

// #include "Config.h"
#include "behaviours/behaviour_base_usb.h"
#include "behaviours/behaviour_clocked.h"
#include "midi/midi_cc_source.h"

#include "usb/multi_usb_handlers.h"
extern MIDIOutputWrapper *apckey25_output;
void apckey25_setOutputWrapper(MIDIOutputWrapper *);

void apckey25_handle_control_change(uint8_t inChannel, uint8_t inNumber, uint8_t inValue);
void apckey25_handle_note_on(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity);
void apckey25_handle_note_off(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity);
void apckey25_handle_pitchbend(uint8_t inChannel, int bend);

class DeviceBehaviour_APCKey25 : 
    virtual public DeviceBehaviourUSBBase, 
    virtual public ClockedBehaviour,
    virtual public MIDI_CC_Source
{
    public:
        uint16_t vid = 0x09e8, pid = 0x0027;
        virtual uint32_t get_packed_id () override { return (this->vid<<16 | this->pid); }

        DeviceBehaviour_APCKey25() : DeviceBehaviourUSBBase() {
            // initialise the CCs that this device can translate into ParameterInputs
            this->addCCParameterInput("Knob1", "APCKey25", (byte)48);
            this->addCCParameterInput("Knob2", "APCKey25", (byte)49);
            this->addCCParameterInput("Knob3", "APCKey25", (byte)50);
            this->addCCParameterInput("Knob4", "APCKey25", (byte)51);
            this->addCCParameterInput("Knob5", "APCKey25", (byte)52);
            this->addCCParameterInput("Knob6", "APCKey25", (byte)53);
            this->addCCParameterInput("Knob7", "APCKey25", (byte)54);
            this->addCCParameterInput("Knob8", "APCKey25", (byte)55);
            // this->addParameterInput("PitchBend", "Keystep", (byte)2, (byte)1);
        }

        virtual const char *get_label() override {
            return (char*)"APCKey25";
        }
        virtual bool receives_midi_notes() override { return true; }

        virtual void receive_control_change(uint8_t channel, uint8_t number, uint8_t value) override {
            //Serial.printf("DeviceBehaviour_Keystep::receive_control_change(%i, %i, %i)\n", channel, number, value);
            MIDI_CC_Source::update_parameter_inputs_cc(number, value, channel);
        }

        // virtual void receive_pitch_bend(uint8_t channel, int16_t value) override {
        //     //Serial.printf("DeviceBehaviour_Keystep::receive_pitch_bend(%i, %i)\n", channel, value);
        //     MIDI_CC_Source::update_parameter_inputs_pitch_bend(value, channel);
        // }

        // FLASHMEM 
        virtual void setup_callbacks() override {
            this->device->setHandleNoteOn(apckey25_handle_note_on);
            this->device->setHandleNoteOff(apckey25_handle_note_off);
            this->device->setHandleControlChange(apckey25_handle_control_change);
            // this->device->setHandlePitchChange(apckey25_handle_pitchbend);
        }
};

extern DeviceBehaviour_APCKey25 *behaviour_apckey25;
