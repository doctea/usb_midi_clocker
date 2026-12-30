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

#ifdef ENABLE_PARAMETERS
    #include "session/parameter_knob.h"
    #include "session/function_knob.h"
#endif

#ifdef USE_UCLOCK
    #include "uClock.h"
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
// A chord spread, for set_up_chord_spread(): where each output and its pattern start
// (FlexiArpOutput's degree is from 1)
struct FlexiArpSpread {
    int8_t degree;
    int8_t next_mode;
    int8_t change_every;    // notes between moves; 0 never moves
    int8_t octave;
    int8_t pulses;          // in 16 steps
    int8_t duration;        // in steps
};
static const FlexiArpSpread FLEXIARP_CHORD_SPREAD[NUM_FLEXIARP_PATTERNS] = {
    { 1, NEVER,     0, 3, 2, 6 },   // A: the root, low, in half notes
    { 2, NEVER,     0, 4, 2, 6 },   // B: the chord's second note, with A
    { 3, BOUNCE_UP, 2, 4, 4, 3 },   // C: quarter notes, from the third note, bouncing through the chord
    { 1, UP,        1, 5, 8, 1 },   // D: eighths up the chord, higher
};

class VirtualBehaviour_FlexiArp : public VirtualBehaviour_EuclidianBase {
  public:
    // for storing the next 3 source_ids (first is regular source_id variable in DeviceBehaviourUltimateBase) for the 4 FlexiArp patterns
    source_id_t source_ids[NUM_FLEXIARP_PATTERNS-1] = { -1, -1, -1 };
    // "Flexi All": every channel's notes as well, to route them all with one connection
    source_id_t all_source_id = -1;

    VirtualBehaviour_FlexiArp() : DeviceBehaviourUltimateBase () {
        this->output_processor = new MIDIOutputProcessor(this);

        // one FlexiArpOutput per source, each an independent arpeggiator; the patterns trigger them
        for (int i = 0 ; i < NUM_FLEXIARP_PATTERNS ; i++) {
            char label[32];
            snprintf(label, 32, "Flexi Out %c", 'A' + i);
            FlexiArpOutput* output = new FlexiArpOutput(label, this, i+1);
            this->arp_outputs[i] = output;
            this->output_processor->addNode(output);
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

    // The four outputs spread the current chord (FLEXIARP_CHORD_SPREAD): A and B hold its root and
    // second note; C bounces through it; D walks up it, higher. Each pattern gets a rhythm for its
    // part. (Starter defaults, src/starter_defaults.cpp; the patterns otherwise start empty.)
    void set_up_chord_spread() {
        for (int i = 0 ; i < NUM_FLEXIARP_PATTERNS ; i++) {
            const FlexiArpSpread &spread = FLEXIARP_CHORD_SPREAD[i];
            FlexiArpOutput* output = this->arp_outputs[i];
            output->set_arp(spread.degree, spread.next_mode, spread.change_every);
            output->set_quantise_mode(QUANTISE_MODE_CHORD);
            output->set_octave(spread.octave);
            EuclidianPattern* pattern = static_cast<EuclidianPattern*>(this->sequencer->get_pattern(i));
            pattern->set_default_arguments(
                16,
                spread.pulses,
                1,
                spread.duration
            );
        }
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
        if (this->all_source_id >= 0)
            midi_matrix_manager->processNoteOn(this->all_source_id, note, velocity);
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
        if (this->all_source_id >= 0)
            midi_matrix_manager->processNoteOff(this->all_source_id, note, velocity);
    }

    #ifdef ENABLE_PARAMETERS
        // Session device-knob pages: "Groups" (as EucDrums), then 3 unused.
        // Then the one page per channel on the next bank row. 
        // The top row edits pattern N, the bottom row output N: always output N, whichever output the pattern is
        // routed to; the page name shows a re-routing. See docs/session-knobs.md.
        virtual uint8_t get_lane_knob_page_count() override {
            return 1 + NUM_FLEXIARP_PATTERNS + 3;   // 0 is groups, 1-3 are unused for now, 4-7 are the patterns
        }

        virtual bool get_lane_knob_page(uint8_t index, LaneKnobPage& page) override {
            if (index >= this->get_lane_knob_page_count())
                return false;
            page = LaneKnobPage();
            if (index == 0)
                return this->get_groups_page(page);

            if (index == 1 || index == 2 || index == 3)
                // Not used yet
                return false;

            // put the channels 1-4 on banks 5 to 8
            const uint8_t channel = index - 4;
            this->build_arp_output_knobs();
            this->place_arp_pattern_row(channel, &page.knobs[0]);
            this->place_arp_output_row(channel, &page.knobs[LaneKnobPage::knobs_per_row]);
            page.name = this->arp_page_name(channel);

            #ifdef ENABLE_SCREEN
                // flash the whole page in the pattern's colour, as in its menu pages
                EuclidianPattern* pattern = this->get_pattern(channel);
                if (pattern != nullptr) {
                    for (uint8_t knob = 0; knob < LaneKnobPage::knob_count; ++knob)
                        page.knobs[knob].set_colour(pattern->get_colour());
                }
            #endif
            return true;
        }

        #ifdef ENABLE_SCREEN
            // "Groups": the densities page; a channel: its pattern's page, then its output's
            virtual uint8_t get_lane_knob_menu_pages(uint8_t index, page_t** pages, uint8_t capacity) override {

                if (index == 0)
                    return VirtualBehaviour_EuclidianBase::get_lane_knob_menu_pages(index, pages, capacity);

                if (index > 0 && index < 4)
                    //Not used yet
                    return 0;

                const uint8_t channel = index - 4;
                uint8_t count = 0;
                EuclidianPattern* pattern = this->get_pattern(channel);
                if (count < capacity && pattern != nullptr && pattern->menu_page != nullptr)
                    pages[count++] = pattern->menu_page;

                FlexiArpOutput* output = this->arp_outputs[channel];
                if (count < capacity && output != nullptr && output->menu_page != nullptr)
                    pages[count++] = output->menu_page;
                    
                return count;
            }
        #endif

    private:
        FlexiArpOutput* arp_outputs[NUM_FLEXIARP_PATTERNS] = {};

        struct ArpOutputKnobs {
            ParameterKnob* degree = nullptr;
            ParameterKnob* next_mode = nullptr;
            ParameterKnob* change_every = nullptr;
            FunctionKnob* octave = nullptr;
        };
        ArpOutputKnobs arp_output_knobs[NUM_FLEXIARP_PATTERNS];
        bool arp_output_knobs_built = false;
        char arp_page_names[NUM_FLEXIARP_PATTERNS][24] = {};

        static ParameterKnob* make_whole_number_knob(FloatParameter* parameter, const char* label, const char* owner_label) {
            if (parameter == nullptr)
                return nullptr;
            ParameterKnob* knob = new ParameterKnob(parameter, label, owner_label);
            knob->value_step = whole_number_step(parameter);
            return knob;
        }

        // Parameters exist once setup is done, so the knobs are made on first use.
        void build_arp_output_knobs() {
            if (this->arp_output_knobs_built)
                return;
            this->arp_output_knobs_built = true;

            for (uint8_t channel = 0; channel < NUM_FLEXIARP_PATTERNS; ++channel) {
                FlexiArpOutput* output = this->arp_outputs[channel];
                if (output == nullptr)
                    continue;
                ArpOutputKnobs& knobs = this->arp_output_knobs[channel];
                ParameterList* parameters = output->get_parameters();
                const char* owner = output->label;
                knobs.degree = make_whole_number_knob(find_parameter(parameters, "Base Degree"), "Base degree", owner);
                knobs.next_mode = make_whole_number_knob(find_parameter(parameters, "Next mode"), "Next mode", owner);
                knobs.change_every = make_whole_number_knob(find_parameter(parameters, "Change every"), "Change every", owner);
                knobs.octave = new FunctionKnob(
                    "Octave",
                    owner,
                    [](void* context) -> double {
                        return static_cast<MIDINoteOutput*>(context)->get_octave();
                    },
                    [](void* context, double value) {
                        static_cast<MIDINoteOutput*>(context)->set_octave(static_cast<int_fast8_t>(value + 0.5));
                    },
                    output,
                    0,
                    10
                );
            }
        }

        static void place_arp_knob(LaneKnob& slot, DirectControlHost* host, const DirectControl* control, const char* short_label) {
            if (
                host == nullptr
                || control == nullptr
            )
                return;
            slot = LaneKnob(host, control, short_label);
        }

        // pattern N's steps, pulses, rotation and duration, as on EucDrums' pattern pages
        void place_arp_pattern_row(uint8_t channel, LaneKnob* row) {
            static const char* const short_labels[LaneKnobPage::knobs_per_row] = {"Stps", "Puls", "Rot", "Dur"};
            EuclidianPattern* pattern = this->get_pattern(channel);
            if (pattern == nullptr)
                return;
            for (uint8_t control = 0; control < LaneKnobPage::knobs_per_row; ++control)
                place_arp_knob(row[control], pattern, pattern->get_direct_control(control), short_labels[control]);
        }

        // output N: base degree, next mode, change every, octave
        void place_arp_output_row(uint8_t channel, LaneKnob* row) {
            ArpOutputKnobs& knobs = this->arp_output_knobs[channel];
            place_arp_knob(row[0], knobs.degree, knobs.degree, "Degr");
            place_arp_knob(row[1], knobs.next_mode, knobs.next_mode, "Next");
            place_arp_knob(row[2], knobs.change_every, knobs.change_every, "Evry");
            place_arp_knob(row[3], knobs.octave, knobs.octave, "Oct");
        }

        // "Pat2 / Out B"; "Pat2>Out C / Out B" when pattern 2 is routed to another output
        const char* arp_page_name(uint8_t channel) {
            char* name = this->arp_page_names[channel];
            const size_t size = sizeof(this->arp_page_names[channel]);
            const unsigned number = channel + 1;
            const char letter = 'A' + channel;
            const char* routed_to = nullptr;
            EuclidianPattern* pattern = this->get_pattern(channel);
            if (pattern != nullptr)
                routed_to = pattern->get_output_label();
            FlexiArpOutput* output = this->arp_outputs[channel];
            if (
                routed_to == nullptr
                || output == nullptr
                || strcmp(routed_to, output->label) == 0
            ) {
                snprintf(name, size, "Pat%u / Out %c", number, letter);
                return name;
            }
            snprintf(name, size, "Pat%u>%s / Out %c", number, short_output_name(routed_to), letter);
            return name;
        }

        // "Flexi Out C" -> "Out C"
        static const char* short_output_name(const char* label) {
            static const char prefix[] = "Flexi ";
            if (strncmp(label, prefix, sizeof(prefix) - 1) == 0)
                return label + sizeof(prefix) - 1;
            return label;
        }
    #endif
};

extern VirtualBehaviour_FlexiArp *behaviour_flexiarp;

#endif // ENABLE_FLEXIARP
