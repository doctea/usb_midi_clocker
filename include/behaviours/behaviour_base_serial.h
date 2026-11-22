#ifndef BEHAVIOUR_BASE_SERIAL__INCLUDED
#define BEHAVIOUR_BASE_SERIAL__INCLUDED

#include <shared_debug.h>
#include "behaviours/behaviour_base.h"

#include "midi/midi_mapper_matrix_types.h"
#include "midi/midi_mapper_matrix_manager.h"

#include <util/atomic.h>

#include <LinkedList.h>

// a hardware MIDI device over HardwareSerial uart (ie on DIN or stereo jack)
class DeviceBehaviourSerialBase : virtual public DeviceBehaviourUltimateBase {
    public:
        serial_midi_number_t input_midi_number = -1;
        serial_midi_number_t output_midi_number = -1;
        midi::MidiInterface<midi::SerialMIDI<HardwareSerial>> *input_device = nullptr;
        midi::MidiInterface<midi::SerialMIDI<HardwareSerial>> *output_device = nullptr;

        DeviceBehaviourSerialBase() = default;
        virtual ~DeviceBehaviourSerialBase() = default;

        virtual bool receives_midi_notes()  override { return this->input_device!=nullptr; }
        virtual bool transmits_midi_notes() override { return this->output_device!=nullptr; }
        virtual const char *get_indicator() override;

        bool connected_flag = false;
        uint32_t debug_clock_messages = 0;

        virtual bool is_connected() override {
            //return this->output_device!=nullptr || this->input_device!=nullptr;
            return this->connected_flag;
        }

        virtual int getType() override {
            return BehaviourType::serial;
        }

        virtual int8_t get_serial_midi_input_port() override { return input_device != nullptr ? input_midi_number : -1; }
        virtual int8_t get_serial_midi_output_port() override { return output_device != nullptr ? output_midi_number : -1; }

        //FLASHMEM
        virtual void connect_device_output(midi::MidiInterface<midi::SerialMIDI<HardwareSerial>> *device) {
            if (device==nullptr) return;

            //if (this->debug) Serial.printf(F("DeviceBehaviourSerialBase#connect_device_output connecting device %p\n"), device);
            this->output_device = device;
            this->connected_flag = true;
            this->output_midi_number = midi_matrix_manager->get_serial_midi_number_for_device(device);

            this->indicator_done = false;
            this->init();
        }
        //FLASHMEM
        virtual void connect_device_input(midi::MidiInterface<midi::SerialMIDI<HardwareSerial>> *device) {
            if (device==nullptr) return;
            //if (!is_connected()) return;

            //device->begin(MIDI_CHANNEL_OMNI);
            //device->turnThruOff();

            //if (this->debug) Serial.printf(F("DeviceBehaviourSerialBase#connect_device_input connecting %p\n"), device);
            this->input_device = device;
            this->connected_flag = true;
            this->input_midi_number = midi_matrix_manager->get_serial_midi_number_for_device(device);
            
            this->indicator_done = false;
            //Serial.printf(F("about to call setup_callbacks on %s..\n"), this->get_label()); Serial_flush();
            this->setup_callbacks();
            //Serial.printf(F("about to call init on %s..\n"), this->get_label()); Serial_flush();
            this->init();
        }
        
        // remove handlers that might already be set on this port -- new ones assigned below thru setup_callbacks functions
        //FLASHMEM
        virtual void disconnect_device() {
            //if (this->device==nullptr) return;
            if (!is_connected()) return;

            this->connected_flag = false;
            
            if (this->input_device==nullptr) return;

            this->input_device->setHandleNoteOn(nullptr);
            this->input_device->setHandleNoteOff(nullptr);
            this->input_device->setHandleControlChange(nullptr);
            this->input_device->setHandleClock(nullptr);
            this->input_device->setHandleStart(nullptr);
            this->input_device->setHandleStop(nullptr);
            this->input_device->setHandleSystemExclusive((void (*)(uint8_t *, unsigned int))nullptr);
            this->input_device->setHandlePitchBend(nullptr);
            this->input_device = nullptr;
        }

        virtual void read() override {
            ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
                if (!is_connected() || this->input_device==nullptr) return;
                //Serial.println("DeviceBehaviourSerialBase#read() about to go into loop..");
                while(this->input_device->read()); 
                //Serial.println("DeviceBehaviourSerialBase#read() came out of loop..");
            }
        };

        virtual void actualSendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel = 0) override {
            if (!is_connected() || this->output_device==nullptr) return;
            if (!is_valid_note(note)) return;
            if (this->debug) Serial_printf(F("DeviceBehaviour_SerialBase#%s#sendNoteOn(%i, %i, %i)!\n"), get_label(), note, velocity, channel);
            //Serial.printf("%s#actualSendNoteOn(%i, %i, %i)\t(in DeviceBehaviourSerialBase)\n", get_label(), note, velocity, channel);
            this->output_device->sendNoteOn(note, velocity, channel);
        };
        virtual void actualSendNoteOff(uint8_t note, uint8_t velocity, uint8_t channel = 0) override {
            if (!is_connected() || this->output_device==nullptr) return;
            if (!is_valid_note(note)) return;
            if (this->debug) Serial_printf("%s#actualSendNoteOff(%i, %i, %i)\t(in DeviceBehaviourSerialBase)\n", get_label(), note, velocity, channel);
            this->output_device->sendNoteOff(note, velocity, channel);
        };
        virtual void actualSendControlChange(uint8_t number, uint8_t value, uint8_t channel = 0) override {
            if (!is_connected() || this->output_device==nullptr) return;
            this->output_device->sendControlChange(number, value, channel);
        };
        virtual void actualSendRealTime(uint8_t message) override {
            if (!is_connected() || this->output_device==nullptr) {
                if (this->debug && message != midi::Clock)
                    Serial_printf("%s: DIN realtime=%02X skipped connected=%d output=%p\n",
                        get_label(), (unsigned int)message, is_connected(), (void*)this->output_device);
                return;
            }
            this->output_device->sendRealTime((midi::MidiType)message);
            if (this->debug) {
                if (message == midi::Clock) {
                    ++debug_clock_messages;
                    if (debug_clock_messages == 1 || debug_clock_messages % 24 == 0)
                        Serial_printf("%s: DIN port=%d Clock F8 submitted count=%lu\n",
                            get_label(), output_midi_number + 1, (unsigned long)debug_clock_messages);
                } else {
                    if (message == midi::Start) debug_clock_messages = 0;
                    Serial_printf("%s: DIN port=%d realtime=%02X submitted\n",
                        get_label(), output_midi_number + 1, (unsigned int)message);
                }
            }
        };
        virtual void actualSendPitchBend(int16_t bend, uint8_t channel = 0) {
            if (!is_connected() || this->output_device==nullptr) return;
            this->output_device->sendPitchBend(bend, channel);
        }

        #ifdef ENABLE_SCREEN
            //FLASHMEM
            virtual MenuItemList *make_menu_items_device() override;
        #endif        
};

#endif