#ifdef ENABLE_MIDILIGHTS_DEDICATED

#pragma once

#include <Arduino.h>

#include "Config.h"

// microlidian !

#ifdef ENABLE_MICROLIDIAN

#include "behaviours/behaviour_base_usb.h"
#include "behaviours/behaviour_clocked.h"
//#include "behaviours/behaviour_modwheelreceiver.h"
#include "project.h"
#include "clock.h"

#include "usb/multi_usb_handlers.h"

//#include "parameters/MIDICCParameter.h"

/*void midilights_control_change(byte channel, byte number, byte value);
void midilights_note_on(byte channel, byte pitch, byte value);
void midilights_note_off(byte channel, byte pitch, byte value);*/

class DeviceBehaviour_MIDILights : virtual public DeviceBehaviourUSBBase, virtual public ClockedBehaviour { //}, public ModwheelReceiver {
    //using ClockedBehaviour::DeviceBehaviourUltimateBase;
    using ClockedBehaviour::DeviceBehaviourUltimateBase::parameters;
    /*using DeviceBehaviourUltimateBase::receive_note_on;
    using DeviceBehaviourUltimateBase::receive_note_off;*/
    using ClockedBehaviour::on_tick;
    
    public:
        //uint16_t vid = 0x09e8, pid = 0x0028;
        uint16_t vid = 0x1337, pid = 0x117E;
        virtual uint32_t get_packed_id() override  { return (this->vid<<16 | this->pid); }

        virtual const char *get_label() override {
            return "MIDILights";
        }
        virtual bool transmits_midi_notes() { return false; }
        virtual bool receives_midi_notes()  { return false; }

        source_id_t source_id_2 = -1;

        virtual void setup_callbacks() override {
            //behaviour_apcmini = this;
            /*this->device->setHandleControlChange(midilights_control_change);
            this->device->setHandleNoteOn(midilights_note_on);
            this->device->setHandleNoteOff(midilights_note_off);*/
            Serial_println(F("DeviceBehaviour_MIDILights#setup_callbacks()")); Serial_flush();
        };

        //virtual void receive_note_on(uint8_t channel, uint8_t note, uint8_t velocity) override;
        //virtual void receive_note_off(uint8_t channel, uint8_t note, uint8_t velocity) override;

        /*virtual void init() override {
            Serial.println("DeviceBehaviour_CraftSynth#init()"); Serial_flush();
            started = false;
        }*/

        /*virtual void read() { Serial.println("CraftSynth#read"); };
        virtual void send_clock(uint32_t ticks) { Serial.println("CraftSynth#send_clock"); };
        virtual void loop(uint32_t ticks) { Serial.println("CraftSynth#loop");};
        virtual void on_tick(uint32_t ticks) {Serial.println("CraftSynth#on_tick");};
        virtual void on_restart() {Serial.println("CraftSynth#on_restart");};
        virtual void receive_note_on(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity) { Serial.println("CraftSynth#receive_note_on"); };
        virtual void note_off(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity) { Serial.println("CraftSynth#note_off"); };
        virtual void receive_control_change (uint8_t inChannel, uint8_t inNumber, uint8_t inValue) { Serial.println("CraftSynth#receive_control_change");};*/

};

//void craftsynth_setOutputWrapper(MIDIOutputWrapper *);
extern DeviceBehaviour_MIDILights *behaviour_midilights;

#endif
#endif
