#pragma once

#include <Arduino.h>
#include "Config.h" 

#ifdef ENABLE_EUCLIDIAN

#include "bpm.h"

#include "behaviours/behaviour_base.h"

#include "sequencer/Euclidian.h"
#include "outputs/output_processor.h"
#include "outputs/output.h"

#include "midi/midi_mapper_matrix_manager.h"
#include "session/lane_lock.h"
#include "session/lane_knobs.h"
#include "session/parameter_knob.h"
#ifdef ENABLE_SHUFFLE
    #include "sequencer/shuffle.h"
#endif

#ifdef USE_UCLOCK
    #include "uclock.h"
#endif


class VirtualBehaviour_EuclidianRhythms : virtual public DeviceBehaviourUltimateBase {
  EuclidianSequencer *sequencer = nullptr;
  MIDIOutputProcessor *output_processor = nullptr;

  public:
    source_id_t source_id_2 = -1;
    source_id_t source_id_3 = -1;
    source_id_t source_id_4 = -1;

    const int MISC_CHANNEL_8 = 8;
    const int MISC_CHANNEL_9 = 9;

    VirtualBehaviour_EuclidianRhythms() : DeviceBehaviourUltimateBase () {
        this->output_processor = new FullDrumKitAndBassMIDIOutputProcessor(this);
        this->sequencer = new EuclidianSequencer(
            output_processor->get_available_outputs(), 
            "DrumPat ",
            20
        );
        this->output_processor->addNode(new MIDIDrumOutput("Misc8", this, 0, MISC_CHANNEL_8));
        this->output_processor->addNode(new MIDIDrumOutput("Misc9", this, 0, MISC_CHANNEL_9));
        output_processor->configure_sequencer(sequencer);
        sequencer->initialise_patterns();
        sequencer->reset_patterns();
        output_processor->setup_parameters();
        
        // registering the shuffle callback is now done within the sequencer itself 
        // (with a TODO note that it should probably be optional so that we can decide to register
        // from behaviours etc if we want to know about shuffle events and/or do anything differently)

        // #ifdef USE_UCLOCK
        //     #ifdef ENABLE_SHUFFLE
        //         shuffle_pattern_wrapper.register_shuffle_callback(
        //             [=](uint32_t step, uint8_t track) {
        //                 this->on_step_shuffled(track, step);
        //             }
        //         );
        //     #endif
        //     /*int8_t shuff[] = { 
        //         (int8_t)0, (int8_t)0, (int8_t)3, (int8_t)0, (int8_t)0, (int8_t)-3, (int8_t)0, (int8_t)0, 
        //         (int8_t)0, (int8_t)0, (int8_t)3, (int8_t)0, (int8_t)0, (int8_t)-3, (int8_t)0, (int8_t)0
        //     };*/
        //     /*int8_t shuff[] = { 
        //         (int8_t)-2, (int8_t)2, (int8_t)3, (int8_t)3, (int8_t)3, (int8_t)-3, (int8_t)-2, (int8_t)3, 
        //         (int8_t)1, (int8_t)3, (int8_t)3, (int8_t)1, (int8_t)-2, (int8_t)-2, (int8_t)-1, (int8_t)0
        //     };
        //     uClock.setTrackShuffleTemplate(1, shuff, 16);
        //     uClock.setTrackShuffle(1, true);
        //     */
        //     //uClock.setShuffle(true);
        // #endif
    }

    virtual const char *get_label() override {
        return (const char*)"Euclidian Rhythms";
    }

    virtual int getType() override {
        return BehaviourType::virt;
    }

    virtual void on_tick(uint32_t ticks) override {
        if (sequencer->is_running()) 
            sequencer->on_tick(ticks);
        if (output_processor->is_enabled())
            output_processor->process();
        /*if (is_bpm_on_sixteenth(ticks)) 
            this->sequencer->on_step(BPM_CURRENT_STEP_OF_PHRASE);
        if (is_bpm_on_sixteenth(ticks),PPQN-1) 
            this->sequencer->on_step_end(BPM_CURRENT_STEP_OF_PHRASE);
        if (is_bpm_on_beat(ticks))
            this->sequencer->on_beat(BPM_CURRENT_BEAT_OF_PHRASE);*/
    };

    virtual void loop(uint32_t ticks) override {
        output_processor->loop();
        sequencer->on_loop(ticks);
    }

    virtual void release_outputs() override {
        sequencer->release_outputs();
    }

    uint8_t get_lock_target_count() const {
        return sequencer ? sequencer->get_number_patterns() : 0;
    }

    SimplePattern* get_lock_target(uint8_t index) {
        return sequencer && index < sequencer->get_number_patterns()
            ? sequencer->get_pattern(index)
            : nullptr;
    }

    EuclidianPattern* get_pattern(uint8_t index) {
        return static_cast<EuclidianPattern*>(get_lock_target(index));
    }

    void set_all_patterns_locked(bool locked) {
        if (!sequencer) return;
        for (uint8_t i = 0; i < sequencer->get_number_patterns(); ++i)
            sequencer->get_pattern(i)->set_locked(locked);
    }

    // Session lane lock: lock = seed lock (keeps the variation), freeze = every pattern locked
    virtual bool supports_lane_lock() override { return true; }
    virtual bool supports_lane_lock_without_freeze() override { return true; }
    virtual LaneLock get_lane_lock() override { return lane_lock_get(this->sequencer); }
    virtual void set_lane_lock(LaneLock lock) override { lane_lock_set(this->sequencer, lock); }

    #ifdef ENABLE_PARAMETERS
        // Session device-knob pages: "Groups" first, then two patterns per page.
        ScaledParameterKnob *lane_density_knobs[4] = {};
        ParameterKnob *lane_master_density_knob = nullptr;
        ParameterKnob *lane_mutation_knob = nullptr;
        ParameterKnob *lane_shuffle_knobs[2] = {};
        bool lane_knobs_built = false;

        static FloatParameter *find_parameter(ParameterList *list, const char *label) {
            if (list == nullptr)
                return nullptr;
            for (auto *parameter : *list) {
                if (strcmp(parameter->label, label) == 0)
                    return parameter;
            }
            return nullptr;
        }

        // Parameters exist once setup is done, so the knobs are made on first use.
        void build_lane_knobs() {
            if (this->lane_knobs_built)
                return;
            this->lane_knobs_built = true;

            static const char *const density_labels[4] = {"Density 1", "Density 2", "Density 3", "Density 4"};
            ParameterList *parameters = this->get_parameters();
            for (uint8_t group = 0; group < 4; ++group) {
                char label[24];
                snprintf(label, sizeof(label), "Global density %u", static_cast<unsigned>(group));
                FloatParameter *density = find_parameter(parameters, label);
                if (density == nullptr)
                    continue;
                // the density knobs show and set what you hear: the group times the master density
                this->lane_density_knobs[group] = new ScaledParameterKnob(
                    density,
                    density_labels[group],
                    this->get_label(),
                    [](void *context) -> float {
                        return static_cast<EuclidianSequencer *>(context)->get_master_density_factor();
                    },
                    this->sequencer
                );
            }

            // multiplies all four groups, keeping their proportions: centre = as set, left = x0, right = x1.5
            FloatParameter *master_density = find_parameter(parameters, "Master density");
            if (master_density != nullptr) {
                this->lane_master_density_knob = new ParameterKnob(master_density, "Master density", this->get_label());
                this->lane_master_density_knob->formatter = [](float normal, char *buffer, size_t capacity) {
                    snprintf(buffer, capacity, "x%.2f", euclidian_master_density_factor(normal));
                };
            }

            FloatParameter *mutation = find_parameter(parameters, "Mutation amount");
            if (mutation != nullptr) {
                // a whole number (0-8), so one knob step per value
                this->lane_mutation_knob = new ParameterKnob(
                    mutation,
                    "Mutation amount",
                    this->get_label(),
                    1.0 / (MAXIMUM_MUTATION_COUNT - MINIMUM_MUTATION_COUNT)
                );
            }

            #ifdef ENABLE_SHUFFLE
                static const char *const shuffle_labels[2] = {"Shuffle 0", "Shuffle 1"};
                ParameterList *shuffle_parameters = shuffle_pattern_wrapper.getParameters();
                for (uint8_t track = 0; track < 2; ++track) {
                    char label[24];
                    snprintf(label, sizeof(label), "Shuffle amount %u", static_cast<unsigned>(track));
                    FloatParameter *shuffle = find_parameter(shuffle_parameters, label);
                    if (shuffle != nullptr)
                        this->lane_shuffle_knobs[track] = new ParameterKnob(shuffle, shuffle_labels[track], this->get_label());
                }
            #endif
        }

        virtual uint8_t get_lane_knob_page_count() override {
            uint8_t pattern_pages = (this->get_lock_target_count() + 1) / 2;
            if (pattern_pages > LaneKnobPage::max_pages - 1)
                pattern_pages = LaneKnobPage::max_pages - 1;
            return 1 + pattern_pages;
        }

        virtual bool get_lane_knob_page(uint8_t index, LaneKnobPage &page) override {
            if (index >= this->get_lane_knob_page_count())
                return false;
            page = LaneKnobPage();

            if (index == 0) {
                // top row: the 4 density groups; bottom row: master density, mutation, shuffle 1 and 2
                this->build_lane_knobs();
                page.name = "Groups";

                static const char *const density_short_labels[4] = {"Dens1", "Dens2", "Dens3", "Dens4"};
                for (uint8_t group = 0; group < 4; ++group) {
                    ScaledParameterKnob *density = this->lane_density_knobs[group];
                    if (density == nullptr)
                        continue;
                    page.knobs[group] = LaneKnob(density, density, density_short_labels[group]);
                    page.knobs[group].hold_source = density;    // held while master is at x0
                    // detent where the patterns play their pulses as written (the default density)
                    page.knobs[group].add_detent(DEFAULT_DENSITY / MAXIMUM_DENSITY);
                }

                if (this->lane_master_density_knob != nullptr) {
                    page.knobs[4] = LaneKnob(this->lane_master_density_knob, this->lane_master_density_knob, "Mast", true);
                    page.knobs[4].add_detent(0.5);      // x1: the groups as set
                }

                if (this->lane_mutation_knob != nullptr)
                    page.knobs[5] = LaneKnob(this->lane_mutation_knob, this->lane_mutation_knob, "Mut");

                for (uint8_t track = 0; track < 2; ++track) {
                    ParameterKnob *shuffle = this->lane_shuffle_knobs[track];
                    if (shuffle == nullptr)
                        continue;
                    const char *short_label = (track == 0) ? "Shuf0" : "Shuf1";
                    // -1..1, no shuffle in the middle
                    page.knobs[6 + track] = LaneKnob(shuffle, shuffle, short_label, true);
                    page.knobs[6 + track].add_detent(0.5);  // no shuffle
                    // shuffle is shared by the whole system, so freezing this lane doesn't stop it
                    page.knobs[6 + track].frozen_with_lane = false;
                }
                
                return true;
            }

            // two patterns per page: the top row edits the first, the bottom row the second
            static const char *const pattern_short_labels[4] = {"Steps", "Pulse", "Rot", "Dur"};
            static char page_names[LaneKnobPage::max_pages][24];
            const uint8_t first_pattern = (index - 1) * 2;
            const char *pattern_names[2] = {"-", "-"};
            for (uint8_t half = 0; half < 2; ++half) {
                EuclidianPattern *pattern = this->get_pattern(first_pattern + half);
                if (pattern == nullptr)
                    continue;
                if (pattern->get_output_label() != nullptr)
                    pattern_names[half] = pattern->get_output_label();
                for (uint8_t control = 0; control < 4; ++control) {
                    page.knobs[half * 4 + control] = LaneKnob(
                        pattern,
                        pattern->get_direct_control(control),
                        pattern_short_labels[control]
                    );
                }
            }
            snprintf(page_names[index], sizeof(page_names[index]), "%.10s/%.10s", pattern_names[0], pattern_names[1]);
            page.name = page_names[index];
            return true;
        }
    #endif

    virtual void sendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel) override {
        // this was/should really be receive_note_on ...
        //if (this->debug) 
        if (this->debug) Serial_printf(F("behaviour_euclidianrhythms#receive_note_on(\tchannel %i,\tnote %i,\tvelocity %i) with source_id %i: \n"), channel, note, velocity, source_id);
        if (channel==GM_CHANNEL_DRUMS) {
            midi_matrix_manager->processNoteOn(this->source_id, note, MIDI_MAX_VELOCITY, channel);
        } else if (channel==MISC_CHANNEL_8) {
            midi_matrix_manager->processNoteOn(this->source_id_3, note, MIDI_MAX_VELOCITY);
        } else if (channel==MISC_CHANNEL_9) {
            midi_matrix_manager->processNoteOn(this->source_id_4, note, MIDI_MAX_VELOCITY);
        } else {
            midi_matrix_manager->processNoteOn(this->source_id_2, note, MIDI_MAX_VELOCITY);
        }
    }
    virtual void sendNoteOff(uint8_t note, uint8_t velocity, uint8_t channel) override {
        // this was/should really be receive_note_off !
        //if (this->debug) Serial.printf(F("!! behaviour_lestrum#receive_note_off(\tchannel %i,\tnote %i,\tvelocity %i)with source_id %i: \n"), channel, note, velocity, source_id_2);
        if (this->debug) Serial_printf(F("behaviour_euclidianrhythms#receive_note_off(\tchannel %i,\tnote %i,\tvelocity %i) with source_id %i: \n"), channel, note, velocity, source_id);
        if (channel==GM_CHANNEL_DRUMS) {
            midi_matrix_manager->processNoteOff(this->source_id, note, MIDI_MIN_VELOCITY, channel);
        } else if (channel==MISC_CHANNEL_8) {
            midi_matrix_manager->processNoteOff(this->source_id_3, note, MIDI_MIN_VELOCITY);
        } else if (channel==MISC_CHANNEL_9) {
            midi_matrix_manager->processNoteOff(this->source_id_4, note, MIDI_MIN_VELOCITY);
        } else {
            midi_matrix_manager->processNoteOff(this->source_id_2, note, MIDI_MIN_VELOCITY);
        }
    }


    bool already_initialised = false;
    //FLASHMEM 
    // also initialises menu items!
    virtual ParameterList *initialise_parameters() override {
        Serial_printf("%s#initialise_parameters()...", this->get_label());
        if (already_initialised && this->parameters!=nullptr)
            return this->parameters;

        DeviceBehaviourUltimateBase::initialise_parameters();

        // initialises sequencer/pattern parameters and add them to the host object's parameters list so that they will get saved and reloaded
        ParameterList *sequencer_parameters = sequencer->getParameters(); 
        for (auto* p : *sequencer_parameters) {
            this->parameters->add(p);
        }

        //Serial.printf(F("Finished initialise_parameters() in %s\n"), this->get_label());

        already_initialised = true;

        return parameters;
    }

    #ifdef ENABLE_SCREEN
        virtual MenuItemList *make_menu_items() override {
            MenuItemList *menuitems = DeviceBehaviourUltimateBase::make_menu_items();

            menuitems->add(new LambdaActionItem("Lock all Euclidean patterns", [this]() {
                this->set_all_patterns_locked(true);
            }));
            menuitems->add(new LambdaActionItem("Unlock all Euclidean patterns", [this]() {
                this->set_all_patterns_locked(false);
            }));

            this->sequencer->make_menu_items(
                menu, 
                Euclidian::CombinePageOption::COMBINE_LOCKS_WITH_CIRCLE 
                | Euclidian::CombinePageOption::COMBINE_MODULATION_WITH_MUTATION 
                | Euclidian::CombinePageOption::COMBINE_PATTERN_MODULATION_WITH_PATTERN,
                "EuclidianDrums"
            );
            this->output_processor->create_menu_items(true, "Drum outputs", "EuclidianDrums");

            return menuitems;
        }

        virtual bool show_dedicated_parameters_page() {
            return false;
        }
    #endif

    virtual void setup_saveable_settings() override {
        DeviceBehaviourUltimateBase::setup_saveable_settings();
        // Register sequencer as a child; sl_setup_all will call sequencer->setup_saveable_settings()
        // @@TODO: think there may be a problem here now where the sequencer's parameters are added twice?
        register_child(this->sequencer);
        register_child(this->output_processor);
    }

    void debug_lock() {
        Serial_println("Debugging Euclidian lock");
        this->sequencer->set_mutation_count(0);
        EuclidianPattern *pattern = (EuclidianPattern*)this->sequencer->get_pattern(10);
        pattern->set_pulses(16);
        pattern->set_steps(16);
        pattern->set_locked(true);
        pattern->set_shuffle_track(1);
        this->sequencer->set_add_phrase_enabled(false);
        this->sequencer->set_mutation_count(0);
        this->sequencer->set_fills_enabled(false);
    }

    void debug_shuffle(uint8_t index) {
        Serial_printf("Debugging Euclidian shuffle %d\n", index);
        int8_t shuffle_75[] = {0, 12, 0, 12, 0, 12, 0, 12}; //, 12, 0, 12, 0, 12, 0, 12};
        shuffle_pattern_wrapper[index]->set_steps(shuffle_75, sizeof(shuffle_75));
        shuffle_pattern_wrapper[index]->update_target();
    }

    void debug_simples() {
        Serial_println("Debugging Euclidian simples");
        for (int i = 0; i < this->sequencer->get_number_patterns(); i++) {
            EuclidianPattern *pattern = (EuclidianPattern*)this->sequencer->get_pattern(i);
            if (strcmp(pattern->get_output_label(), "Kick") == 0
                || strcmp(pattern->get_output_label(), "Clap") == 0 
                || strcmp(pattern->get_output_label(), "CHH") == 0 
                // || strcmp(pattern->get_output_label(), "OHH") == 0
            ) 
                continue;

            BaseOutput *output = pattern->get_output();
            if (output) {
                output->set_enabled(false);
            }
        }
    }

};


extern VirtualBehaviour_EuclidianRhythms *behaviour_euclidianrhythms;


#endif