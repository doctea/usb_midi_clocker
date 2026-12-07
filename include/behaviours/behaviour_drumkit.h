#pragma once

#include <Arduino.h>

#include "midi/midi_mapper_matrix_manager.h"

#include "Config.h"
#include "behaviours/behaviour_base_serial.h"

#include "midi/Drums.h"

void drumkit_note_on(byte channel, byte pitch, byte velocity);
void drumkit_note_off(byte channel, byte pitch, byte velocity);

class DeviceBehaviour_DrumKit : virtual public DeviceBehaviourSerialBase {
    public:
        DeviceBehaviour_DrumKit () : DeviceBehaviourSerialBase () {}

        source_id_t source_id_2 = -1;

        virtual const char *get_label() override {
            return "Drumkit";
        }

        //FLASHMEM // crashes on setup if in FLASHMEM ?
        virtual void setup_callbacks() override {
            Serial_println(F("DeviceBehaviour_DrumKit#setup_callbacks.."));
            this->input_device->setHandleNoteOn(drumkit_note_on);
            this->input_device->setHandleNoteOff(drumkit_note_off);
        }

        virtual void receive_note_on(byte channel, byte note, byte velocity) override {
            if (note==GM_NOTE_ACOUSTIC_SNARE)   note = GM_NOTE_ELECTRIC_SNARE;
            if (note==GM_NOTE_LOW_FLOOR_TOM)    note = GM_NOTE_HI_MID_TOM;

            DeviceBehaviourSerialBase::receive_note_on(channel, note, velocity);
        }

        virtual void receive_note_off(byte channel, byte note, byte velocity) override {
            if (note==GM_NOTE_ACOUSTIC_SNARE)   note = GM_NOTE_ELECTRIC_SNARE;
            if (note==GM_NOTE_LOW_FLOOR_TOM)    note = GM_NOTE_HI_MID_TOM;

            DeviceBehaviourSerialBase::receive_note_off(channel, note, velocity);
        }
};

extern DeviceBehaviour_DrumKit *behaviour_drumkit;
