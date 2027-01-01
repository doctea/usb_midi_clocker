#ifndef BEHAVIOUR_MICROLIDIAN__INCLUDED
#define BEHAVIOUR_MICROLIDIAN__INCLUDED

#include <Arduino.h>

#include "Config.h"

// microlidian !

#ifdef ENABLE_MICROLIDIAN

#include "behaviours/behaviour_base_usb.h"
#include "behaviours/behaviour_clocked.h"
#include "midi/midi_cc_source.h"
//#include "behaviours/behaviour_modwheelreceiver.h"
#include "project.h"
#include "clock.h"

#include "usb/multi_usb_handlers.h"

#include <Drums.h>

//#include "parameters/MIDICCParameter.h"

void microlidian_control_change(byte channel, byte number, byte value);
void microlidian_note_on(byte channel, byte pitch, byte value);
void microlidian_note_off(byte channel, byte pitch, byte value);

class DeviceBehaviour_Microlidian : virtual public DeviceBehaviourUSBBase, virtual public DividedClockedBehaviour, virtual public MIDI_CC_Source { //}, public ModwheelReceiver {
    //using ClockedBehaviour::DeviceBehaviourUltimateBase;
    using DividedClockedBehaviour::DeviceBehaviourUltimateBase::parameters;
    using DeviceBehaviourUltimateBase::receive_note_on;
    using DeviceBehaviourUltimateBase::receive_note_off;
    using ClockedBehaviour::on_tick;
    
    public:

        DeviceBehaviour_Microlidian() : DividedClockedBehaviour() {
            this->addParameterInput("uM-Env1", "Microlidian", (byte)1 /*MUSO_CC_CV_1*/, (byte)1);
            this->addParameterInput("uM-Env2", "Microlidian", (byte)7 /*MUSO_CC_CV_2*/, (byte)1);
            this->addParameterInput("uM-Env3", "Microlidian", (byte)11 /*MUSO_CC_CV_3*/, (byte)1);
            this->addParameterInput("uM-Env4", "Microlidian", (byte)71 /*MUSO_CC_CV_4*/, (byte)1);
            this->addParameterInput("uM-Env5", "Microlidian", (byte)74 /*MUSO_CC_CV_5*/, (byte)1);
        }

        //uint16_t vid = 0x09e8, pid = 0x0028;
        uint16_t vid = 0x2E8A, pid = 0x000A;        // Seeed xiao RP2040 IDs
        uint16_t vid2 = 0x1337, pid2 = 0xBEEF;      // Microlidian custom IDs
        virtual uint32_t get_packed_id() override  { return (this->vid<<16 | this->pid); }
        virtual uint32_t get_packed_id2() { return (this->vid2<<16 | this->pid2); }
        virtual bool matches_identifiers(uint32_t packed_id) override {
            return packed_id==get_packed_id() || packed_id==get_packed_id2();
        }

        virtual const char *get_label() override {
            return "Microlidian";
        }
        // todo: make this able to send drums and bass notes
        virtual bool transmits_midi_notes() { return false; }
        virtual bool receives_midi_notes() { return true; }

        source_id_t source_id_2 = -1;

        virtual void setup_callbacks() override {
            //behaviour_apcmini = this;
            this->device->setHandleControlChange(microlidian_control_change);
            this->device->setHandleNoteOn(microlidian_note_on);
            this->device->setHandleNoteOff(microlidian_note_off);
            Serial_println(F("DeviceBehaviour_Microlidian#setup_callbacks()")); Serial_flush();
        };

        virtual void receive_note_on(uint8_t channel, uint8_t note, uint8_t velocity) override;
        virtual void receive_note_off(uint8_t channel, uint8_t note, uint8_t velocity) override;

        virtual void receive_control_change (uint8_t channel, uint8_t number, uint8_t value) override {
            this->update_parameter_inputs_cc(number, value, channel);
        }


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
extern DeviceBehaviour_Microlidian *behaviour_microlidian;

#endif
#endif