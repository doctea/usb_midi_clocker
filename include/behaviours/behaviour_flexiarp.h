#pragma once

#include <Arduino.h>
#include "Config.h" 

#ifdef ENABLE_FLEXIARP

#include "bpm.h"

#include "behaviours/behaviour_euclidian_base.h"

#include "sequencer/Euclidian.h"
#include "outputs/output_flexiarp.h"
#include "outputs/output_processor.h"
#include "outputs/output.h"

#include "midi/midi_mapper_matrix_manager.h"

#ifdef USE_UCLOCK
    #include "uclock.h"
#endif

/*
Sooo, we have 4 flexiarp output nodes.
These can be triggered by any of the 4 patterns in the flexiarp sequencer.
When triggered, they will send noteOn/noteOff events to the MIDI matrix manager, with a source_id corresponding to the MIDI channel set for the flexiarp output node (1-4). 
This way, the flexiarp output nodes can be used as independent sources in the MIDI matrix, and can be routed to any destination(s) in the matrix.
And we can combine multiple flexiarp output nodes to the same MIDI channel, in order to have multiple patterns triggering the same output channel, if desired.
TODO: perhaps we want to update the FlexiArp Output UI so that it instead shows the source_id (1-4) instead of the MIDI channel, since the MIDI channel is just a proxy for the source_id, and the source_id is what actually matters in the matrix.
Orrrr, maybe we just need to limit the MIDI channel to the actual source_id (1-4) and not allow any other values.
*/

const int NUM_FLEXIARP_PATTERNS = 4;

// FlexiArp: 4 Euclidean patterns, each triggering one of 4 arpeggiator outputs.
// The sequencer, lane lock, knob pages and menus are shared with EucDrums, in behaviour_euclidian_base.h.
class VirtualBehaviour_FlexiArp : public VirtualBehaviour_EuclidianBase {
  public:
    // for storing the next 3 source_ids (first is regular source_id variable in DeviceBehaviourUltimateBase) for the 4 FlexiArp patterns
    source_id_t source_ids[NUM_FLEXIARP_PATTERNS-1] = { -1, -1, -1 };

    VirtualBehaviour_FlexiArp() : DeviceBehaviourUltimateBase () {
        this->output_processor = new MIDIOutputProcessor(this);

        // one FlexiArpOutput per source, each an independent arpeggiator; the patterns trigger them
        for (int i = 0 ; i < NUM_FLEXIARP_PATTERNS ; i++) {
            char label[32];
            snprintf(label, 32, "FlexiArp Ch%i", i+1);
            this->output_processor->addNode(new FlexiArpOutput(label, this, i+1));
        }

        #ifdef ENABLE_SCREEN
            this->menu_group_name = "FlexiArp";
            this->outputs_menu_title = "FlexiArp outputs";
            // only 4 patterns, so the circle page can share the grid page
            this->menu_combine_pages = Euclidian::CombinePageOption::COMBINE_CIRCLE_WITH_GRID
                | Euclidian::CombinePageOption::COMBINE_LOCKS_WITH_CIRCLE
                | Euclidian::CombinePageOption::COMBINE_MODULATION_WITH_MUTATION
                | Euclidian::CombinePageOption::COMBINE_PATTERN_MODULATION_WITH_PATTERN;
        #endif
        this->setup_sequencer("FlexiPat ", NUM_FLEXIARP_PATTERNS);
    }

    virtual const char *get_label() override {
        return (const char*)"FlexiArp";
    }
    // Session: can go on a lane (session/session_lanes.h)
    virtual LaneRole get_lane_role() override {
        return LaneRole::Generator;
    }

    virtual bool transmits_midi_notes() override { return true; }

    virtual void actualSendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel) override {
        // Route to appropriate matrix source based on channel
        if (channel>1 && channel <= NUM_FLEXIARP_PATTERNS) {
            midi_matrix_manager->processNoteOn(this->source_ids[channel - 2], note, velocity);
        } else {
            midi_matrix_manager->processNoteOn(this->source_id, note, velocity);
        }
    }

    // virtual void sendNoteOff(uint8_t note, uint8_t velocity, uint8_t channel) override {
    virtual void actualSendNoteOff(uint8_t note, uint8_t velocity, uint8_t channel) override {
        if (this->debug) Serial_printf(F("behaviour_flexiarp#sendNoteOff(\tchannel %i,\tnote %i,\tvelocity %i) with source_id %i\n"), channel, note, velocity, source_id);
        
        // Route to appropriate matrix source based on channel
        if (channel>1 && channel <= NUM_FLEXIARP_PATTERNS) {
            midi_matrix_manager->processNoteOff(this->source_ids[channel - 2], note, velocity);
        } else {
            midi_matrix_manager->processNoteOff(this->source_id, note, velocity);
        }
    }
};

extern VirtualBehaviour_FlexiArp *behaviour_flexiarp;

#endif // ENABLE_FLEXIARP
