
#include "Config.h"

#include "project.h"

#include "midi/midi_mapper_matrix_manager.h"

#include "behaviours/behaviour_manager.h"

#include "behaviours/behaviour_apckey25.h"
#include "behaviours/behaviour_apcmini.h"
#include "behaviours/behaviour_bamble.h"
#include "behaviours/behaviour_beatstep.h"
#include "behaviours/behaviour_bitbox.h"
#include "behaviours/behaviour_craftsynth.h"
#include "behaviours/behaviour_dptlooper.h"
#include "behaviours/behaviour_drumkit.h"
#include "behaviours/behaviour_keystep.h"
#include "behaviours/behaviour_lestrum.h"
#include "behaviours/behaviour_microlidian.h"
#include "behaviours/behaviour_mpk49.h"
#include "behaviours/behaviour_neutron.h"
#include "behaviours/behaviour_skulptsynth.h"

#include "behaviours/behaviour_kawair50.h"
#include "behaviours/behaviour_midimuso_4pv.h"
#include "behaviours/behaviour_midimuso_4mv.h"

#include "behaviours/behaviour_cvinput.h"
#include "behaviours/behaviour_cvoutput.h"

#include "behaviours/behaviour_opentheremin.h"
#include "behaviours/behaviour_midibassproxy.h"
#include "behaviours/behaviour_arpeggiator.h"

#include "behaviours/behaviour_gate_sequencer.h"

#include "behaviours/behaviour_euclidianrhythms.h"
#include "behaviours/behaviour_turingmachine.h"
#include "behaviours/behaviour_acid.h"
#include "behaviours/behaviour_flexiarp.h"

#include "behaviours/behaviour_progression.h"

#include "behaviours/behaviour_displayer.h"

#include "behaviours/behaviour_midilooper.h"

#include "behaviours/behaviour_td3.h"

#include "midi/midi_mapper_update_wrapper_menus.h"

#include "midi/midi_looper.h"
#include "midi/midi_pc_usb.h"

MIDIMatrixManager *midi_matrix_manager = nullptr;
MIDIMatrixManager* MIDIMatrixManager::inst_ = nullptr;

void begin_midi_matrix_target_transform_change(DeviceBehaviourUltimateBase *behaviour) {
    if (midi_matrix_manager != nullptr)
        midi_matrix_manager->begin_behaviour_transform_change(behaviour);
}

void end_midi_matrix_target_transform_change(DeviceBehaviourUltimateBase *behaviour) {
    if (midi_matrix_manager != nullptr)
        midi_matrix_manager->end_behaviour_transform_change(behaviour);
}

bool midi_matrix_has_held_harmony() {
    return midi_matrix_manager != nullptr
        && midi_matrix_manager->held_harmony.is_active();
}

// Emergency boot-isolation switch: instantiate manager but skip registration graph setup.
#ifndef SAFE_MINIMAL_MATRIX_BOOT
#define SAFE_MINIMAL_MATRIX_BOOT 0
#endif

MIDIMatrixManager* MIDIMatrixManager::getInstance() {
    if (inst_ == nullptr) {
        void *mem = malloc(sizeof(MIDIMatrixManager));
        if (mem == nullptr) {
            Serial_println(F("!! MIDIMatrixManager::getInstance() malloc failed"));
            return nullptr;
        }
        inst_ = new (mem) MIDIMatrixManager();
    }
    return inst_;
}

#ifdef ENABLE_LOOPER
source_id_t MIDIMatrixManager::register_source(MIDITrack *loop_track, const char *handle, uint8_t default_channel, MIDIEndpointOwner *owner, const char *role) {
    if (loop_track==nullptr) return -1;
    source_id_t sid = this->register_source(handle, default_channel, owner, role);
    if (sid >= 0)
        loop_track->source_id = sid;
    return sid;
}
#endif
source_id_t MIDIMatrixManager::register_source(DeviceBehaviourUltimateBase *device, const char *handle, uint8_t default_channel, const char *role) {
    if (device==nullptr) return -1;
    source_id_t sid = this->register_source(handle, default_channel, device, role);
    if (sid >= 0)
        device->source_id = sid;
    return sid;
}

#ifdef ENABLE_LOOPER
void MIDIMatrixManager::connect(MIDITrack *track, DeviceBehaviourUltimateBase *device) {
    if (track==nullptr || device==nullptr) return;
    this->connect(track->source_id, device->target_id);
}
#endif
void MIDIMatrixManager::connect(DeviceBehaviourUltimateBase *device, const char *handle) {
    if (device==nullptr || handle==nullptr) return;
    this->connect(device->source_id, this->get_target_id_for_handle(handle)); //this->get_target_id_for_handle->target_id);
}

// initialise the output pointers, initialise the outputs and assign them to their defaults
//FLASHMEM 
void setup_midi_mapper_matrix_manager() {
    //Serial.println(F("##### setup_midi_mapper_matrix_manager..")); Serial_flush();
    midi_matrix_manager = MIDIMatrixManager::getInstance();

    #ifdef ENABLE_PROGRESSION
        behaviour_progression->source_id            = midi_matrix_manager->register_source("Progression", 0, behaviour_progression, "Main");
        behaviour_progression->source_id_chord_octave = midi_matrix_manager->register_source("Prog.chord", 0, behaviour_progression, "Chord");
        behaviour_progression->source_id_bass       = midi_matrix_manager->register_source("Prog.Bass", 0, behaviour_progression, "Bass");
        behaviour_progression->source_id_topline    = midi_matrix_manager->register_source("Prog.Top", 0, behaviour_progression, "Top");
    #endif

    // owners for serial MIDI ports that don't have a behaviour attached; created on demand
    MIDIPortOwner *serial_port_owners[NUM_MIDI_OUTS] = {};
    auto get_serial_port_owner = [&serial_port_owners](int port) -> MIDIEndpointOwner* {
        if (serial_port_owners[port] == nullptr) {
            char port_label[MIDIPortOwner::MAX_LABEL];
            snprintf(port_label, sizeof(port_label), "MIDI Port %i", port + 1);
            serial_port_owners[port] = new MIDIPortOwner(port_label);
            midi_matrix_manager->register_port_owner(serial_port_owners[port]);
        }
        return serial_port_owners[port];
    };

    /// ---- set up TRS MIDI ins + outs according to what is configured
    // for remembering which serial midi connections are mapped to defined devices
    bool midi_out_used[NUM_MIDI_OUTS]; //= {false, false, false, false, false, false, false, false};
    bool midi_in_used[NUM_MIDI_OUTS]; // = {false, false, false, false, false, false, false, false};
    for (int i = 0 ; i < NUM_MIDI_OUTS ; i++) {
        midi_out_used[i] = midi_in_used[i] = false;
    }

    for (int i = 0 ; i < NUM_MIDI_OUTS ; i++) {
        char label[30];

        // every port gets an owner, so the MIDI Ports page can show what occupies its jacks
        get_serial_port_owner(i);

        Serial_printf("Checking/setting up midi_out_serial[%i].. ", i); Serial_flush();

        // first check all the possible serial output devices that have behaviours or names/known channels we can set up
        #ifdef ENABLE_BITBOX
            if (&ENABLE_BITBOX==midi_out_serial[i]) {
                midi_out_used[i] = true;
                snprintf(label, 29, "S%i : Bitbox : ch 1", i+1);
                midi_matrix_manager->register_target(make_midioutputwrapper((const char*)label, behaviour_bitbox, 1), label, nullptr, "ch1");
                snprintf(label, 29, "S%i : Bitbox : ch 2", i+1);
                midi_matrix_manager->register_target(make_midioutputwrapper((const char*)label, behaviour_bitbox, 2), label, nullptr, "ch2");
                snprintf(label, 29, "S%i : Bitbox : ch 3", i+1);
                midi_matrix_manager->register_target(make_midioutputwrapper((const char*)label, behaviour_bitbox, 3), label, nullptr, "ch3");
                snprintf(label, 29, "S%i : Bitbox : ch 10", i+1);
                midi_matrix_manager->register_target(make_midioutputwrapper((const char*)label, behaviour_bitbox, GM_CHANNEL_DRUMS), label, nullptr, "ch10");
            }
        #endif
        #ifdef ENABLE_NEUTRON
            if (&ENABLE_NEUTRON==midi_out_serial[i]) {
                midi_out_used[i] = true;
                snprintf(label, 29, "S%i : Neutron : ch 1", i+1);
                behaviour_neutron->target_id = midi_matrix_manager->register_target(make_midioutputwrapper((const char*)label, behaviour_neutron));
            }
        #endif
        #ifdef ENABLE_MAMMB33
            if (&ENABLE_MAMMB33==midi_out_serial[i]) {
                midi_out_used[i] = true;
                snprintf(label, 29, "S%i : MAM MB33 : ch 1", i+1);
                midi_matrix_manager->register_target(make_midioutputwrapper(label, &ENABLE_MAMMB33, 1), label, get_serial_port_owner(i), "MB33"); // for MB33
            }
        #endif
        #ifdef ENABLE_DISTING
            if (&ENABLE_DISTING==midi_out_serial[i]) {
                midi_out_used[i] = true;
                snprintf(label, 29, "S%i : Disting : ch 1", i+1);
                midi_matrix_manager->register_target(make_midioutputwrapper((const char*)label, &ENABLE_DISTING, 1), label, get_serial_port_owner(i), "Disting");
            }
        #endif
        #ifdef ENABLE_BEHRINGER_EDGE_SERIAL
            if (&ENABLE_BEHRINGER_EDGE_SERIAL==midi_out_serial[i]) {
                midi_out_used[i] = true;
                // clock only so don't register as a target
            }
        #endif
        #ifdef ENABLE_BEHRINGER_EDGE_DEDICATED
            if (&ENABLE_BEHRINGER_EDGE_DEDICATED==midi_out_serial[i]) {
                midi_out_used[i] = true;
                // clock only so don't register as a target
            }
        #endif
        #ifdef ENABLE_KAWAI_R50
            if (&ENABLE_KAWAI_R50==midi_out_serial[i]) {
                midi_out_used[i] = true;
                snprintf(label, 29, "S%i : Kawai R50 : ch 10", i+1);
                behaviour_kawair50->target_id = midi_matrix_manager->register_target(make_midioutputwrapper(label, behaviour_kawair50, 10));
            }
        #endif
        #ifdef ENABLE_MIDIMUSO_4MV
            if (&ENABLE_MIDIMUSO_4MV==midi_out_serial[i]) {
                midi_out_used[i] = true;
                for (int n = 0 ; n < 4 ; n++) {
                    snprintf(label, 30, "S%i : MIDIMuso 4MV %i", i+1, n+1);
                    static const char *const voice_roles[4] = { "Voice 1", "Voice 2", "Voice 3", "Voice 4" };
                    behaviour_midimuso_4mv->voice_target_id[n] = midi_matrix_manager->register_target(make_midioutputwrapper(label, behaviour_midimuso_4mv, n+1), label, nullptr, voice_roles[n]);
                }
                snprintf(label, 30, "S%i : MIDIMuso 4MV Auto", i+1);
                behaviour_midimuso_4mv->target_id = midi_matrix_manager->register_target(make_midioutputwrapper(label,  behaviour_midimuso_4mv, 5), label, nullptr, "Auto");
            }
        #endif
        #ifdef ENABLE_MIDIMUSO_4PV
            if (&ENABLE_MIDIMUSO_4PV==midi_out_serial[i]) {
                midi_out_used[i] = true;
                snprintf(label, 30, "S%i : MIDIMuso 4PV", i+1);
                behaviour_midimuso_4pv->target_id = midi_matrix_manager->register_target(make_midioutputwrapper(label, (DeviceBehaviourUltimateBase *)behaviour_midimuso_4pv, (byte)1, (int8_t)4));
            }
        #endif
        #ifdef ENABLE_SKULPTSYNTH_SERIAL
            if (&ENABLE_SKULPTSYNTH_SERIAL==midi_out_serial[i]) {
                midi_out_used[i] = true;
                snprintf(label, 30, "S%i : SkulptSynth : ch 1", i+1);
                behaviour_skulptsynth->target_id = midi_matrix_manager->register_target(make_midioutputwrapper(label, behaviour_skulptsynth, 1));
            }
        #endif
        // #if defined(ENABLE_CRAFTSYNTH) && !defined(ENABLE_CRAFTSYNTH_USB)
        // TODO: add CraftSynth serial support if needed?
        // snprintf(label, 30, "S%i : CraftSynth : ch 1", i+1);
        //     midi_out_serial[5] 
        //     midi_matrix_manager->register_target(new MIDIOutputWrapper(label, midi_out_serial[5], 1));
        //     midi_out_serial_clock_enabled[5] = true;
        // #endif

        #ifdef ENABLE_DPT_LOOPER
            if (&ENABLE_DPT_LOOPER==midi_out_serial[i]) {
                midi_out_used[i] = true;
                behaviour_dptlooper->target_id = midi_matrix_manager->register_target(make_midioutputwrapper("DPT Looper", behaviour_dptlooper));
            }
        #endif  

        // if MIDI slot not used, add the default output
        if (!midi_out_used[i]) {
            snprintf(label, 30, "S%i : MIDIOUT : ch 1", i+1);
            midi_matrix_manager->register_target(make_midioutputwrapper(label, midi_out_serial[i], 1), label, get_serial_port_owner(i), "Out ch1");
        }

        // then check all the possible serial input devices
        #ifdef ENABLE_LESTRUM
            if (&ENABLE_LESTRUM==midi_out_serial[i]) {
                midi_in_used[i] = true;
                behaviour_lestrum->source_id     = midi_matrix_manager->register_source("lestrum_arp", 0, behaviour_lestrum, "Arp");
                behaviour_lestrum->source_id_2   = midi_matrix_manager->register_source("lestrum_pads", 0, behaviour_lestrum, "Pads");
            }
        #endif
        #ifdef ENABLE_DRUMKIT
            if (&ENABLE_DRUMKIT==midi_out_serial[i]) {
                midi_in_used[i] = true;
                behaviour_drumkit->source_id = midi_matrix_manager->register_source("drumkit", 0, behaviour_drumkit);
            }
        #endif

        // if MIDI slot not used, add the default input
        if (!midi_in_used[i]) {
            snprintf(label, 30, "midi_in_%i", i+1);
            midi_matrix_manager->register_source(label, 0, get_serial_port_owner(i), "In");
        }
    }
    // record which behaviours occupy each port's jacks (serial devices connect in setup_behaviour_manager)
    if (behaviour_manager != nullptr && behaviour_manager->behaviours != nullptr) {
        for (unsigned int b = 0 ; b < behaviour_manager->behaviours->size() ; b++) {
            DeviceBehaviourUltimateBase *behaviour = behaviour_manager->behaviours->get(b);
            const int8_t in_port = behaviour->get_serial_midi_input_port();
            const int8_t out_port = behaviour->get_serial_midi_output_port();
            if (in_port >= 0 && in_port < NUM_MIDI_OUTS && in_port == out_port) {
                serial_port_owners[in_port]->add_linked_owner("In+Out", behaviour);
                continue;
            }
            if (in_port >= 0 && in_port < NUM_MIDI_OUTS)
                serial_port_owners[in_port]->add_linked_owner("In", behaviour);
            if (out_port >= 0 && out_port < NUM_MIDI_OUTS)
                serial_port_owners[out_port]->add_linked_owner("Out", behaviour);
        }
    }
    /// ---- end of TRS MIDI setup

    behaviour_sequencer_gates->target_id = midi_matrix_manager->register_target(make_midioutputwrapper((const char*)"Seq. Gate Drums", behaviour_sequencer_gates, 10));

    behaviour_displayer->target_id = midi_matrix_manager->register_target(make_midioutputwrapper((const char*)"Displayer", behaviour_displayer, 1));
    behaviour_displayer->source_id = midi_matrix_manager->register_source("Displayer", 0, behaviour_displayer);

    #ifdef ENABLE_USB

        #ifdef ENABLE_APCKEY25
            midi_matrix_manager->register_target(make_midioutputwrapper("APCKey25", behaviour_apckey25));
            midi_matrix_manager->register_source(behaviour_apckey25, "APCKey25");
        #endif

        #ifdef ENABLE_TD3
            midi_matrix_manager->register_target(make_midioutputwrapper("TD3", behaviour_td3));
            midi_matrix_manager->register_source(behaviour_td3, "TD3");
        #endif      

        #if defined(ENABLE_BAMBLE) && defined(ENABLE_BAMBLE_OUTPUT)
            behaviour_bamble->self_register_midi_matrix_targets(midi_matrix_manager);
        #endif

        #ifdef ENABLE_CRAFTSYNTH_USB
            behaviour_craftsynth->target_id = midi_matrix_manager->register_target(make_midioutputwrapper((const char*)"USB : CraftSynth : ch 1", behaviour_craftsynth, 1));
        #endif

        #ifdef ENABLE_SKULPTSYNTH_USB
            behaviour_skulptsynth->target_id = midi_matrix_manager->register_target(make_midioutputwrapper((const char*)"USB : SkulptSynth : ch 1", behaviour_skulptsynth, 1));
        #endif

        #if defined(ENABLE_BAMBLE) && defined(ENABLE_BAMBLE_INPUT)
            behaviour_bamble->self_register_midi_matrix_sources(midi_matrix_manager);
        #endif
    #endif

    #ifdef ENABLE_PC_USB_MIDI
        // add the sources - these are *from* PC *to* Teensy
        MIDIPortOwner *pc_usb_owner = new MIDIPortOwner("PC USB");
        midi_matrix_manager->register_port_owner(pc_usb_owner);
        pc_usb_sources[0] = midi_matrix_manager->register_source((const char*)"pc_usb_1", 0, pc_usb_owner, "In 1");
        #ifdef USB_MIDI4_SERIAL
            pc_usb_sources[1] = midi_matrix_manager->register_source((const char*)"pc_usb_2", 0, pc_usb_owner, "In 2");
            pc_usb_sources[2] = midi_matrix_manager->register_source((const char*)"pc_usb_3", 0, pc_usb_owner, "In 3");
            pc_usb_sources[3] = midi_matrix_manager->register_source((const char*)"pc_usb_4", 0, pc_usb_owner, "In 4");
        #endif

        #ifdef ENABLE_BAMBLE
            // then, set the output wrapper pointers to the default wrappers (again, from PC to teensy)
            midi_matrix_manager->connect("pc_usb_1", "USB : Bamble : ch 1");
            #ifdef USB_MIDI4_SERIAL
                midi_matrix_manager->connect("pc_usb_2", "USB : Bamble : ch 2");
                midi_matrix_manager->connect("pc_usb_3", "USB : Bamble : drums");
                midi_matrix_manager->connect("pc_usb_4", "USB : Bamble : ch 4");
            #endif
        #endif

        // other direction -- from Teensy to PC
        midi_matrix_manager->register_target(new MIDIOutputWrapper_PC((const char*)"PC : Host : 1", 0, 1), "PC : Host : 1", pc_usb_owner, "Out 1");
        #ifdef USB_MIDI4_SERIAL
            midi_matrix_manager->register_target(new MIDIOutputWrapper_PC((const char*)"PC : Host : 2", 1, 1), "PC : Host : 2", pc_usb_owner, "Out 2");
            midi_matrix_manager->register_target(new MIDIOutputWrapper_PC((const char*)"PC : Host : 3", 2, 1), "PC : Host : 3", pc_usb_owner, "Out 3");
            midi_matrix_manager->register_target(new MIDIOutputWrapper_PC((const char*)"PC : Host : 4", 3, 1), "PC : Host : 4", pc_usb_owner, "Out 4");
        #endif
    #endif

    #ifdef ENABLE_USB
        #ifdef ENABLE_BEATSTEP
            behaviour_beatstep->target_id = midi_matrix_manager->register_target(make_midioutputwrapper((const char*)"USB : Beatstep trans", behaviour_beatstep, 1));
        #endif
    #endif

    #ifdef ENABLE_MPK49
        midi_matrix_manager->register_source(behaviour_mpk49, "mpk49");
        midi_matrix_manager->connect(behaviour_mpk49,       "S1 : Bitbox : ch 3");
    #endif

    #ifdef ENABLE_BEATSTEP
        midi_matrix_manager->register_source(behaviour_beatstep, "beatstep");
        #ifdef ENABLE_BEATSTEP_2
            midi_matrix_manager->register_source(behaviour_beatstep_2,  "beatstep#2");
        #endif
        // midi_matrix_manager->connect(behaviour_beatstep,    "S3 : Neutron : ch 4");
    #endif

    #ifdef ENABLE_KEYSTEP
        midi_matrix_manager->register_source(behaviour_keystep, "keystep");
        // midi_matrix_manager->connect(behaviour_keystep,     "S1 : Bitbox : ch 3");
    #endif

    // instantiate the loop tracks and point them at their default output wrappers
    #ifdef ENABLE_LOOPER
        midi_matrix_manager->register_source(behaviour_midilooper, "loop_track_1");
        behaviour_midilooper->track->source_id = behaviour_midilooper->source_id;  // sync source_id so MIDITrack::sendNoteOn uses the right id
        midi_matrix_manager->register_target(behaviour_midilooper->track, "loop_track_1", 1, behaviour_midilooper, "Record");
        // midi_matrix_manager->connect("loop_track_1",            "S1 : Bitbox : ch 3");
        #ifdef ENABLE_MPK49
            midi_matrix_manager->connect(behaviour_mpk49,           "loop_track_1");
        #endif
    #endif

    #ifdef ENABLE_DRUM_LOOPER
        MIDIPortOwner *drum_looper_owner = new MIDIPortOwner("Drum Looper");
        midi_matrix_manager->register_port_owner(drum_looper_owner);
        midi_matrix_manager->register_source(&drums_loop_track, "drumkit", GM_CHANNEL_DRUMS, drum_looper_owner, "Play");
        midi_matrix_manager->register_target(&drums_loop_track, "loop_track_drums", 1, drum_looper_owner, "Record");
        // midi_matrix_manager->connect("drumkit", "USB : Bamble : drums");
        // midi_matrix_manager->connect("loop_track_drums", "USB : Bamble : drums");
        drums_loop_track.set_quantization_value(0);
        //drums_loop_track.debug = true;
    #endif

    #ifdef ENABLE_MICROLIDIAN
        behaviour_microlidian->source_id     = midi_matrix_manager->register_source("ulidian ch10", GM_CHANNEL_DRUMS, behaviour_microlidian, "ch10");
        behaviour_microlidian->source_id_2   = midi_matrix_manager->register_source("ulidian ch1", 1, behaviour_microlidian, "ch1");
        //behaviour_microlidian->target_id     = midi_matrix_manager->register_target(behaviour_microlidian, "ulidian ch10");
        /*#ifdef ENABLE_DRUMKIT
            // TODO: connect drumkit input to ulidian output
            midi_matrix_manager->connect(behaviour_drumkit, "ulidian ch10");
        #endif*/
        // #ifdef ENABLE_BAMBLE
        //     midi_matrix_manager->connect("ulidian ch10", "USB : Bamble : drums");
        // #endif
    #endif

    #ifdef ENABLE_EUCLIDIAN
        behaviour_euclidianrhythms->source_id   = midi_matrix_manager->register_source("EucRhythms ch10", GM_CHANNEL_DRUMS, behaviour_euclidianrhythms, "ch10");
        behaviour_euclidianrhythms->source_id_2 = midi_matrix_manager->register_source("EucRhythms ch1", 1, behaviour_euclidianrhythms, "ch1");
        behaviour_euclidianrhythms->source_id_3 = midi_matrix_manager->register_source("EucRhythms ch8", 8, behaviour_euclidianrhythms, "ch8");
        behaviour_euclidianrhythms->source_id_4 = midi_matrix_manager->register_source("EucRhythms ch9", 9, behaviour_euclidianrhythms, "ch9");
        //Serial.printf("ENABLE_EUCLIDIAN: connecting source_id=%i to target_id=%i\n", behaviour_euclidianrhythms->source_id, behaviour_sequencer_gates->target_id);
        // midi_matrix_manager->connect(behaviour_euclidianrhythms->source_id, behaviour_sequencer_gates->target_id);
    #endif

    #ifdef ENABLE_TURINGMACHINE
        behaviour_turingmachine->source_id     = midi_matrix_manager->register_source("TM Out A", 1, behaviour_turingmachine, "Out A");
        behaviour_turingmachine->source_ids[0] = midi_matrix_manager->register_source("TM Out B", 2, behaviour_turingmachine, "Out B");
        behaviour_turingmachine->source_ids[1] = midi_matrix_manager->register_source("TM Out C", 3, behaviour_turingmachine, "Out C");
        behaviour_turingmachine->source_ids[2] = midi_matrix_manager->register_source("TM Out D", 4, behaviour_turingmachine, "Out D");
        behaviour_turingmachine->all_source_id = midi_matrix_manager->register_source("TM All", 0, behaviour_turingmachine, "All");
    #endif

    #ifdef ENABLE_ACID
        behaviour_acid->source_id     = midi_matrix_manager->register_source("Acid Out A", 1, behaviour_acid, "Out A");
        behaviour_acid->source_ids[0] = midi_matrix_manager->register_source("Acid Out B", 2, behaviour_acid, "Out B");
        behaviour_acid->source_ids[1] = midi_matrix_manager->register_source("Acid Out C", 3, behaviour_acid, "Out C");
        behaviour_acid->source_ids[2] = midi_matrix_manager->register_source("Acid Out D", 4, behaviour_acid, "Out D");
        behaviour_acid->all_source_id = midi_matrix_manager->register_source("Acid All", 0, behaviour_acid, "All");
    #endif

    #ifdef ENABLE_FLEXIARP
        behaviour_flexiarp->source_id   = midi_matrix_manager->register_source("Flexi Out A", 1, behaviour_flexiarp, "Out A");
        behaviour_flexiarp->source_ids[0] = midi_matrix_manager->register_source("Flexi Out B", 2, behaviour_flexiarp, "Out B");
        behaviour_flexiarp->source_ids[1] = midi_matrix_manager->register_source("Flexi Out C", 3, behaviour_flexiarp, "Out C");
        behaviour_flexiarp->source_ids[2] = midi_matrix_manager->register_source("Flexi Out D", 4, behaviour_flexiarp, "Out D");
        behaviour_flexiarp->all_source_id = midi_matrix_manager->register_source("Flexi All", 0, behaviour_flexiarp, "All");
    #endif

    behaviour_sequencer_gates->source_id = midi_matrix_manager->register_source("Gate Sequencer", GM_CHANNEL_DRUMS, behaviour_sequencer_gates);

    #if defined(ENABLE_APCMINI) && defined(ENABLE_APCMINI_PADS)
        midi_matrix_manager->register_source(behaviour_apcmini, "APCMini Pads");
    #endif

    #if defined(ENABLE_CV_INPUT) && defined(ENABLE_CV_INPUT_PITCH)
        midi_matrix_manager->register_source(behaviour_cvinput_1, "CV input 1");
        midi_matrix_manager->register_source(behaviour_cvinput_2, "CV input 2");
        midi_matrix_manager->register_source(behaviour_cvinput_3, "CV input 3");
    #endif

    #if defined(ENABLE_USB) && defined(ENABLE_OPENTHEREMIN)
        midi_matrix_manager->register_source(behaviour_opentheremin, "OpenTheremin");
    #endif

    #ifdef ENABLE_CV_OUTPUT
        // add the CV output midi targets
        for (size_t i = 0 ; i < cvoutput_configs_size ; i++) {
            char label[30];
            snprintf(label, 30, "CV Output %i Auto", i+1);
            cvoutput_config_t config = cvoutput_configs[i];
            DeviceBehaviour_CVOutput<DAC8574> *behaviour_cvoutput = config.behaviour;
            behaviour_cvoutput->target_id = midi_matrix_manager->register_target(make_midioutputwrapper(label, behaviour_cvoutput, behaviour_cvoutput->CHANNEL_ROUND_ROBIN), label, nullptr, "Auto");
            for (int j = 0 ; j < 4 ; j++) {
                snprintf(label, 30, "CV Output %i %c", i+1, 'A'+j);
                static const char *const voice_roles[4] = { "Voice A", "Voice B", "Voice C", "Voice D" };
                behaviour_cvoutput->voice_target_id[j] = midi_matrix_manager->register_target(make_midioutputwrapper(label, behaviour_cvoutput, j+1), label, nullptr, voice_roles[j]);
            }
        }
    #endif

    // set up 'Bass Proxy' behaviour
    midi_matrix_manager->register_source(behaviour_midibassproxy, "Bass Proxy");
    MIDIOutputWrapper *wrapper = make_midioutputwrapper("Bass Proxy", behaviour_midibassproxy);
    behaviour_midibassproxy->target_id = midi_matrix_manager->register_target(wrapper, "Bass Proxy");
    behaviour_midibassproxy->setHighestNote(4*12);
    behaviour_midibassproxy->setHighestNoteMode(NOTE_LIMIT_MODE::TRANSPOSE);
    behaviour_midibassproxy->setLowestNote(1*12);
    behaviour_midibassproxy->setLowestNoteMode(NOTE_LIMIT_MODE::TRANSPOSE);
    // routing it to itself is refused by the matrix's same-owner rule (MIDIEndpointOwner::allows_self_routing)

    midi_matrix_manager->register_source(behaviour_arpeggiator, "Arpeggiator");
    //MIDIOutputWrapper *arp_wrapper = make_midioutputwrapper("Arp Chords", behaviour_arpeggiator);
    behaviour_arpeggiator->target_id = midi_matrix_manager->register_target(
        make_midioutputwrapper("Arp Chords", behaviour_arpeggiator),
        "Arp Chords", nullptr, "Chords"
    );
    behaviour_arpeggiator->target_id_trigger = midi_matrix_manager->register_target(
        make_midioutputwrapper("Arp Trigger", behaviour_arpeggiator, 2), 
        "Arp Trigger", nullptr, "Trigger"
    );

    // notes held here are what other routes snap to, in place of the global scale or chord
    MIDIPortOwner *harmony_owner = new MIDIPortOwner("Harmony");
    midi_matrix_manager->register_port_owner(harmony_owner);
    midi_matrix_manager->harmony_target_id = midi_matrix_manager->register_target(
        new MIDIOutputWrapper_HeldHarmony("Harmony", &midi_matrix_manager->held_harmony),
        "Harmony",
        harmony_owner,
        "Notes"
    );

    // this default connection doesn't actually work, i think because cos its overridden by loading project settings
    //midi_matrix_manager->connect(behaviour_progression, "CV Output 1 Auto");

    // // connect default mappings
    // #ifdef ENABLE_MAMMB33
    //     midi_matrix_manager->connect("Bass Proxy", "S2 : MAM MB33 : ch 1");
    // #else
    //     //midi_matrix_manager->connect("Bass Proxy", "S2 : MIDIOUT : ch 1");
    // #endif
    // #ifdef ENABLE_BEATSTEP
    //     midi_matrix_manager->connect("beatstep", "Bass Proxy");
    // #endif
    // #ifdef DEBUG_MIDIBASS
    //     behaviour_midibassproxy->debug = wrapper->debug = true; // debug switch for machinegun not working?!
    // #endif
    // #ifdef ENABLE_WORKSHOP_COMPUTER
    //     midi_matrix_manager->register_source(behaviour_manager->find_behaviour_for_label("Workshop Computer"), "Workshop ch10");
    // #endif

    // all sources and targets are registered by now; fix the alphabetical menu order
    midi_matrix_manager->build_sorted_orders();

    //Serial.println(F("##### finished setup_midi_mapper_matrix_manager")); Serial_flush();
    //while(1);
}
