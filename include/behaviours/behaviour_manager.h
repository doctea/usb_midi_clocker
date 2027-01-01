#pragma once

#include <shared_debug.h>
#include "behaviours/behaviour_base.h"
#include "behaviours/behaviour_base_usb.h"
#include "behaviours/behaviour_base_serial.h"
#include "behaviours/behaviour_base_usbserial.h"

#include "behaviours/behaviour_simplewrapper.h"

#include "usb/multi_usb_handlers.h"

#include <GenericList.h>

#ifdef ENABLE_SCREEN
    #include "mymenu.h"
#endif

#ifdef IRQ_PROTECT_USB_CHANGES
    #include <util/atomic.h>
#endif

class DeviceBehaviourManager : public SHDynamic<48, 0> {
    public:
        bool debug = false;

        static DeviceBehaviourManager* getInstance();

        // all of the registered behaviours
        GenericList<DeviceBehaviourUltimateBase *> *behaviours = nullptr;

        // registered behaviours separated by type, so that we can treat them differently for connection and listing purposes
        GenericList<DeviceBehaviourUSBBase *> *behaviours_usb = nullptr;
        GenericList<DeviceBehaviourSerialBase *> *behaviours_serial = nullptr;
        GenericList<DeviceBehaviourUltimateBase *> *behaviours_virtual = nullptr;
        #ifdef ENABLE_USBSERIAL
            GenericList<DeviceBehaviourUSBSerialBase *> *behaviours_usbserial = nullptr;
        #endif

        virtual void setup_saveable_settings() override {
            for (auto* b : *behaviours) {
                //Debug_printf("setup_saveable_settings register_child for %i: %s\n", i, b->get_label());
                register_child(b);
            }
        }

        int start_sort_at = 0;
        template<typename T>
        void registerSorted(T *behaviour, GenericList<T*> *list, bool sort = true) {
            if (behaviour == nullptr) {
                Debug_println(F("registerSorted passed a nullptr!")); Serial_flush();
                return;
            }
            if (!sort) {
                list->add(start_sort_at, behaviour);
                start_sort_at++;
                return;
            }
            // Insert in sorted order based on some criteria, e.g., label
            uint16_t position = 0;
            for (auto* b : *list) {
                if (sort && position < start_sort_at) {
                    ++position;
                    continue;
                }
                if (strcmp(behaviour->get_label(), b->get_label()) < 0) {
                    break;
                }
                ++position;
            }
            list->add(position, behaviour);
        }

        void registerBehaviour(DeviceBehaviourUSBBase *behaviour, bool sort = true) {
            if (behaviour==nullptr) {
                Debug_println(F("registerBehaviour<DeviceBehaviourUSBBase> passed a nullptr!")); Serial_flush();
                return;
            }
            this->registerSorted<DeviceBehaviourUSBBase>(behaviour, this->behaviours_usb, sort);
            this->registerSorted<DeviceBehaviourUltimateBase>(behaviour, this->behaviours, sort);
        }
        void registerBehaviour(DeviceBehaviourSerialBase *behaviour, bool sort = true) {
            if (behaviour==nullptr) {
                Debug_println(F("registerBehaviour<DeviceBehaviourSerialBase> passed a nullptr!")); Serial_flush();
                return;
            }
            Debug_printf(F("registerBehaviour<DeviceBehaviourSerialBase> for %ith item passed %p\n"), behaviours_serial->size(), behaviour); Serial_flush();
            this->registerSorted<DeviceBehaviourSerialBase>(behaviour, this->behaviours_serial, sort);
            Debug_println(F("Added item to behaviours_serial."));
            this->registerSorted<DeviceBehaviourUltimateBase>(behaviour, this->behaviours, sort);
            Debug_println(F("Added item to behaviours."));
        }
        #ifdef ENABLE_USBSERIAL
            void registerBehaviour(DeviceBehaviourUSBSerialBase *behaviour, bool sort = true) {
                if (behaviour==nullptr) {
                    Debug_println(F("registerBehaviour<DeviceBehaviourUSBSerialBase> passed a nullptr!")); Serial_flush();
                    return;
                }
                this->registerSorted<DeviceBehaviourUSBSerialBase>(behaviour, this->behaviours_usbserial, sort);
                this->registerSorted<DeviceBehaviourUltimateBase>(behaviour, this->behaviours, sort);
            }
        #endif
        void registerBehaviour(DeviceBehaviourUltimateBase *behaviour, bool sort = true) {
            if (behaviour==nullptr) {
                Debug_println(F("registerBehaviour<DeviceBehaviourUltimateBase> passed a nullptr!")); Serial_flush();
                return;
            }
            Debug_printf(F("registerBehaviour<DeviceBehaviourUltimateBase> for %ith item passed %p\n"), behaviours->size(), behaviour); Serial_flush();
            this->registerSorted<DeviceBehaviourUltimateBase>(behaviour, this->behaviours_virtual, sort);
            this->registerSorted<DeviceBehaviourUltimateBase>(behaviour, this->behaviours, sort);
        }

        #ifdef ENABLE_USB
            bool attempt_usb_device_connect(uint8_t idx, uint32_t packed_id) {
                // loop over the registered behaviours and if the correct one is found, set it up
                // todo: replace with hashmap lookup?
                unsigned int i = 0;
                for (auto* behaviour : *behaviours_usb) {
                    Debug_printf(F("DeviceBehaviourManager#attempt_usb_device_connect(): checking behaviour %i -- does it match %08X?\n"), i, packed_id);
                    usb_midi_slots[idx].packed_id = packed_id;
                    if (!behaviour->is_connected() && behaviour->matches_identifiers(packed_id)) {
                        Debug_printf(F("\tDetected!  Behaviour %i on usb midi idx %i\n"), i, idx); //-- does it match %u?\n", i, packed_id);
                        behaviour->connect_device(usb_midi_slots[idx].device);
                        usb_midi_slots[idx].behaviour = behaviour;
                        //if (irqs_enabled) __enable_irq();
                        return true;
                    }
                    ++i;
                }
                Debug_printf(F("Didn't find a behaviour for usbmidi device #%u with %08X!\n"), idx, packed_id);

                return false;
            }
        #endif

        #ifdef ENABLE_USBSERIAL
            bool attempt_usbserial_device_connect(uint8_t idx, uint32_t packed_id) {
                // must run with IRQs enabled: connect_device() calls USBSerial begin(), which waits on the USB ISR
                Serial_printf(F("attempt_usbserial_device_connect(idx=%i, packed_id=%08x)...\n"), idx, packed_id); Serial_flush();
                // loop over the registered behaviours and if the correct one is found, set it up
                unsigned int i = 0;
                for (auto* behaviour : *behaviours_usbserial) {
                    if (!usb_serial_slots[idx].usbdevice || usb_serial_slots[idx].packed_id!=packed_id) {
                        Serial_printf(F("WARNING: usb serial device at %i went away!\n"), idx);
                        //if (irqs_enabled) __enable_irq();
                        return false;
                    }
                    Debug_printf(F("DeviceBehaviourManager#attempt_usbserial_device_connect(): checking behaviour %i -- does it match %08X?\n"), i, packed_id);
                    usb_serial_slots[idx].packed_id = packed_id;
                    if (behaviour->matches_identifiers(packed_id)) {
                        Debug_printf(F("\tDetected!  Behaviour %i on usb serial idx %i\n"), i, idx); //-- does it match %u?\n", i, packed_id);
                        Serial_printf(F("\t\tbehaviour name '%s' w/ id %08X, device product name '%s'?\n"), 
                            behaviour->get_label(), 
                            behaviour->get_packed_id(), 
                            usb_serial_slots[idx].usbdevice->product()
                        );
                        behaviour->connect_device(usb_serial_slots[idx].usbdevice);
                        usb_serial_slots[idx].behaviour = behaviour;
                        //if (irqs_enabled) __enable_irq();
                        return true;
                    }
                    ++i;
                }
                Serial_printf(F("Didn't find a behaviour for usbserial device #%u with %08X (%s)!\n"), idx, packed_id, usb_serial_slots[idx].usbdevice->product()); Serial_flush();
                return false;
            }
        #endif

        void do_reads() {
            for (auto* b : *behaviours) {
                //Serial_printf("\tdo_reads on index %i (@%p) about to call read..\n", i, b); Serial_flush();
                //Serial_printf("\t\t%s\n", b->get_label());
                b->read();
                //Serial_printf("\tdo_reads on index %i (@%p) called read..\n", i, b); Serial_flush();
            }
        }
        /*#define SINGLE_FRAME_READ
        void read_midi_serial_devices() {
            #ifdef SINGLE_FRAME_READ
                //int i = 0;
                for (unsigned int i = 0 ; i < NUM_MIDI_OUTS ; i++) {
                    while (midi_out_serial[i]->read());
                }
            #else
                static int counter = 0;
                if (counter>=NUM_MIDI_OUTS) 
                    counter = 0;
                while(midi_out_serial[counter]->read());
                counter++;
            #endif
        }*/
        //#define SINGLE_FRAME_READ_ONCE
        #define SINGLE_FRAME_READ_ALL

        /*void read_midi_usb_devices() {
        #ifdef SINGLE_FRAME_READ_ALL
            for (unsigned int i = 0 ; i < NUM_USB_MIDI_DEVICES ; i++) {
            while(usb_midi_slots[i].device!=nullptr && usb_midi_slots[i].device->read()); //device->read());
            }
        #else
            #ifdef SINGLE_FRAME_READ_ONCE
            //static int counter;
            for (unsigned int i = 0 ; i < NUM_USB_MIDI_DEVICES ; i++) {
                //while(usb_midi_device[i]->read());
                if (usb_midi_slots[i].device!=nullptr && usb_midi_slots[i].device->read()) {
                //usb_midi_device[counter%NUM_USB_MIDI_DEVICES]->sendNoteOn(random(0,127),random(0,127),random(1,16));
                //Serial_printf("%i: read data from %04x:%04x\n", counter, usb_midi_device[i]->idVendor(), usb_midi_device[i]->idProduct());
                }
                //counter++;
            }
            #else
            static int counter;
            // only all messages from one device per loop
            if (counter>=NUM_USB_MIDI_DEVICES)
                counter = 0;
            while(usb_midi_slots[counter].read());
            counter++;
            #endif
        #endif
        }*/

        void send_clocks() {    // replaces behaviours_send_clock
            for (auto* b : *behaviours) {
                //Serial_printf("behaviours#send_clocks calling send_clock on behaviour %i\n", i); Serial_flush();
                b->send_clock(ticks);
                //Serial_printf("behaviours#send_clocks called send_clock on behaviour %i\n", i); Serial_flush();
            }  
        }

        void do_phrase(int phrase) {
            for (auto* b : *behaviours) {
                b->on_phrase(phrase);
            }
        }
        void do_end_phrase(int phrase) {
            for (auto* b : *behaviours) {
                b->on_end_phrase(phrase);
            }
        }

        void do_end_phrase_pre_clock(int phrase) {
            for (auto* b : *behaviours) {
                b->on_end_phrase_pre_clock(phrase);
            }
        }

        void do_bar(int bar) {
            for (auto* b : *behaviours) {
                b->on_bar_prepare(bar);
            }
            for (auto* b : *behaviours) {
                b->on_bar(bar);
            }
        }
        void do_end_bar(int bar) {
            for (auto* b : *behaviours) {
                b->on_end_bar(bar);
            }
        }
        void do_end_beat(int beat) {
            for (auto* b : *behaviours) {
                b->on_end_beat(beat);
            }
        }

        void do_loops() {       // replaces behaviours_loop
            unsigned long temp_tick;
            //noInterrupts();
            temp_tick = ticks;
            for (auto* behaviour : *behaviours) {
                if (behaviour!=nullptr) {
                    //Serial_printf("behaviours#do_loops calling loop on behaviour %i\n", i); Serial_flush();
                    behaviour->loop(temp_tick);
                    //Serial_printf("behaviours#do_loops called loop on behaviour %i\n", i); Serial_flush();
                }
            }
        }

        void do_pre_clock(unsigned long in_ticks) {
            uint_fast8_t i = 0;
            for (auto* b : *behaviours) {
                Debug_printf("About to on_pre_clock() for behaviour #%i at %p...\n", i, b);
                if (b!=nullptr) {
                    Debug_printf("\t\t(named %s)\n", b->get_label()); 
                    Serial_flush();
                    b->on_pre_clock(in_ticks);
                    Debug_printf("finished on_pre_clock() for behaviour #%i...\n", i); Serial_flush();
                }
                ++i;
            }
        }

        void do_ticks(unsigned long in_ticks) { // replaces behaviours_do_tick
            for (auto* b : *behaviours) {
                //Serial_printf("behaviours#do_ticks calling on_tick on behaviour %i\n", i); Serial_flush();
                if (b!=nullptr) {
                    b->on_tick(in_ticks);
                }
                //Serial_printf("behaviours#do_ticks called on_tick on behaviour %i\n", i); Serial_flush();
            }
        }

        void on_restart() {
            for (auto* b : *behaviours) {
                //Serial_printf("behaviours#on_restart calling on_restart on behaviour %i\n", i); Serial_flush();
                if (b!=nullptr) {
                    b->on_restart();
                }
                //Serial_printf("behaviours#on_restart called on_restart on behaviour %i\n", i); Serial_flush();
            }
        }

        void release_outputs() {
            for (auto* behaviour : *behaviours) {
                if (behaviour != nullptr)
                    behaviour->release_outputs();
            }
        }

        #ifdef ENABLE_SCREEN
            //FLASHMEM 
            void create_all_behaviour_menu_items(Menu *menu);
            //FLASHMEM
            void create_single_behaviour_menu_items(Menu *menu, DeviceBehaviourUltimateBase *device);
        #endif

        DeviceBehaviourUltimateBase *find_behaviour_for_label(String label) {
            for (auto* behaviour : *behaviours) {
                if (behaviour!=nullptr && String(behaviour->get_label())==label) {
                    return behaviour;
                }
            }
            return nullptr;
        }

        void reset_all_mappings() {
            for (auto* b : *behaviours) {
                b->reset_all_mappings();
            }
        }

        void kill_all_current_notes() {
            for (auto* b : *behaviours) {
                // todo: only kill if the behaviour is quantising
                b->killCurrentNote();
            }
        }

        #ifdef ENABLE_SCALES
            // Connection policies quantise routed notes; this only lets behaviours that
            // generate notes from the harmony (eg Progression) re-issue them.
            void notify_harmony_changed() {
                for (auto* device : *behaviours) {
                    device->on_harmony_changed();
                }
            }
        #endif

        void notify_behaviours_for_project_change(int8_t project_number) {
            for (auto* b : *behaviours) {
                b->notify_project_changed(project_number);
            }
        }

    private:
        static DeviceBehaviourManager* inst_;
        DeviceBehaviourManager() {
            set_path_segment("behaviours");

            #ifdef ENABLE_USB
                this->behaviours_usb = new GenericList<DeviceBehaviourUSBBase*>();
            #endif
            this->behaviours_serial = new GenericList<DeviceBehaviourSerialBase*>();
            this->behaviours_virtual = new GenericList<DeviceBehaviourUltimateBase*>();
            #ifdef ENABLE_USBSERIAL
                this->behaviours_usbserial = new GenericList<DeviceBehaviourUSBSerialBase*>();
            #endif
            this->behaviours = new GenericList<DeviceBehaviourUltimateBase*>();
        }
        DeviceBehaviourManager(const DeviceBehaviourManager&);
        DeviceBehaviourManager& operator=(const DeviceBehaviourManager&);
};

extern DeviceBehaviourManager *behaviour_manager;

void setup_behaviour_manager();
