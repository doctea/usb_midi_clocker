#pragma once

#include <Arduino.h>
#include "Config.h" 

#ifdef ENABLE_TURINGMACHINE

#include "bpm.h"

#include "behaviours/behaviour_base.h"

#include "sequencer/TuringMachine/TuringMachinePattern.h"
#include "sequencer/Base/Sequencer.h"
#include "outputs/output_processor.h"
#include "outputs/output.h"

#include "midi/midi_mapper_matrix_manager.h"
#include "session/lane_lock.h"

#ifdef USE_UCLOCK
    #include "uclock.h"
#endif

const int NUM_TURINGMACHINE_PATTERNS = 4;

class VirtualBehaviour_TuringMachine : virtual public DeviceBehaviourUltimateBase {
  SimpleSequencer *sequencer = nullptr;
  MIDIOutputProcessor *output_processor = nullptr;

  public:
    // for storing the next 3 source_ids (first is regular source_id variable in DeviceBehaviourUltimateBase) for the 4 TuringMachine patterns
    source_id_t source_ids[NUM_TURINGMACHINE_PATTERNS-1] = { -1, -1, -1 };

    VirtualBehaviour_TuringMachine() : DeviceBehaviourUltimateBase () {
        this->output_processor = new MIDIOutputProcessor(this);
        this->sequencer = new SimpleSequencer(output_processor->get_available_outputs());
       
        // Create TuringMachine pattern(s)
        for (int i = 0 ; i < NUM_TURINGMACHINE_PATTERNS ; i++) {
            char name[10];
            snprintf(name, 10, "TM %i", i+1);
            TuringMachinePattern *tm_pattern = new TuringMachinePattern(
                output_processor->get_available_outputs(),
                name,
                "Seqs"
            );
            char pattern_name[32];
            snprintf(pattern_name, 32, "TM Pattern %i", i+1);
            tm_pattern->set_path_segment(pattern_name);
            tm_pattern->set_steps(16);
            this->sequencer->add_pattern(tm_pattern);
        }

        // Add output nodes for multi-source routing via MIDI channels
        for (int i = 0 ; i < NUM_TURINGMACHINE_PATTERNS ; i++) {
            char label[32];
            snprintf(label, 32, "TuringMachine_%i", i+1);
            this->output_processor->addNode(new MIDINoteOutput(label, this, i+1));
        }

        output_processor->configure_sequencer(sequencer);
        // Note: SimpleSequencer doesn't have initialise_patterns() or reset_patterns()
        // Those methods are specific to EuclidianSequencer
        output_processor->setup_parameters();

        for (int i = 0 ; i < NUM_TURINGMACHINE_PATTERNS ; i++) {
            // Add each TuringMachinePattern to the ParameterManager's available inputs for parameter mapping
            parameter_manager->addInput((TuringMachinePattern*)this->sequencer->get_pattern(i));
        }
    }

    virtual const char *get_label() override {
        return (const char*)"Turing Machine";
    }

    virtual int getType() override {
        return BehaviourType::virt;
    }

    virtual bool transmits_midi_notes() override { return true; }

    // Session lane lock: freeze locks all patterns at once (a locked Turing pattern stops changing its notes).
    // There is no seed to lock, so Lock means Freeze here.
    virtual bool supports_lane_lock() override { return true; }
    virtual LaneLock get_lane_lock() override { return lane_lock_get(this->sequencer); }
    virtual void set_lane_lock(LaneLock lock) override {
        if (lock == LaneLock::Locked)
            lock = LaneLock::Frozen;
        lane_lock_set(this->sequencer, lock);
    }

    virtual void on_tick(uint32_t ticks) override {
        if (sequencer->is_running()) 
            sequencer->on_tick(ticks);
        if (output_processor->is_enabled())
            output_processor->process();
    };

    virtual void loop(uint32_t ticks) override {
        output_processor->loop();
        sequencer->on_loop(ticks);
    }

    virtual void release_outputs() override {
        sequencer->release_outputs();
    }

    // virtual void actualSendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel) override {
    //     if (this->debug) Serial.printf(F("behaviour_turingmachine#actualSendNoteOn(\tchannel %i,\tnote %i,\tvelocity %i) with source_id %i\n"), channel, note, velocity, source_id);
    //     midi_matrix_manager->processNoteOn(this->source_id, note, velocity);
    // }

    // virtual void sendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel) override {
    //     if (this->debug) Serial.printf(F("behaviour_turingmachine#sendNoteOn(\tchannel %i,\tnote %i,\tvelocity %i) with source_id %i\n"), channel, note, velocity, source_id);
        
    virtual void actualSendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel) override {
        // Route to appropriate matrix source based on channel
        if (channel>1 && channel <= NUM_TURINGMACHINE_PATTERNS) {
            midi_matrix_manager->processNoteOn(this->source_ids[channel - 2], note, velocity);
        } else {
            midi_matrix_manager->processNoteOn(this->source_id, note, velocity);
        }
    }

    // virtual void sendNoteOff(uint8_t note, uint8_t velocity, uint8_t channel) override {
    virtual void actualSendNoteOff(uint8_t note, uint8_t velocity, uint8_t channel) override {
        if (this->debug) Serial_printf(F("behaviour_turingmachine#sendNoteOff(\tchannel %i,\tnote %i,\tvelocity %i) with source_id %i\n"), channel, note, velocity, source_id);
        
        // Route to appropriate matrix source based on channel
        if (channel>1 && channel <= NUM_TURINGMACHINE_PATTERNS) {
            midi_matrix_manager->processNoteOff(this->source_ids[channel - 2], note, velocity);
        } else {
            midi_matrix_manager->processNoteOff(this->source_id, note, velocity);
        }
    }

    bool already_initialised = false;
    virtual ParameterList *initialise_parameters() override {
        Serial_printf("%s#initialise_parameters()...", this->get_label());
        if (already_initialised && this->parameters!=nullptr)
            return this->parameters;

        DeviceBehaviourUltimateBase::initialise_parameters();

        // TODO: this differs from the behaviour_flexiarp implementation; investigate if this causes 
        // any issues with parameter initialisation or saving, and unify behaviour if necessary

        // Pattern parameters stay owned by their patterns (saved via the sequencer subtree), as with FlexiArp;
        // getParameters() is still called so they get registered with parameter_manager.
        for (unsigned int i = 0 ; i < sequencer->get_number_patterns() ; i++) {
            sequencer->get_pattern(i)->getParameters(i);
        }

        output_processor->setup_parameters();

        already_initialised = true;

        return parameters;
    }

    #ifdef ENABLE_SCREEN
        virtual MenuItemList *make_menu_items() override {
            MenuItemList *menuitems = DeviceBehaviourUltimateBase::make_menu_items();

            this->sequencer->make_menu_items(
                menu,
                0xFF,   // TODO: make proper CombinePageOption for TuringMachine (its different from Euclidians)
                "TuringMachine"
            );
            this->output_processor->create_menu_items(true, "TuringMachine outputs", "TuringMachine");

            return menuitems;
        }

        virtual bool show_dedicated_parameters_page() {
            return false;
        }
    #endif

    virtual void setup_saveable_settings() override {
        DeviceBehaviourUltimateBase::setup_saveable_settings();
        // Register sequencer as a child; sl_setup_all will call sequencer->setup_saveable_settings()
        register_child(this->sequencer);
        register_child(this->output_processor);
    }

};


extern VirtualBehaviour_TuringMachine *behaviour_turingmachine;

#endif