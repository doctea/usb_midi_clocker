#pragma once

#include <Arduino.h>
#include "Config.h"

#if defined(ENABLE_PROGRESSION) && defined(ENABLE_SCALES)

#include "bpm.h"

#include "behaviours/behaviour_base.h"

#include "sequencer/Euclidian.h"
#include "outputs/output_processor.h"
#include "outputs/output.h"

#include "midi/midi_mapper_matrix_manager.h"

#include "behaviour_apcmini.h"  // so that we can use apcmini for UI
#include "session/session_scenes.h"
#include "session/session_scene_context.h"
#ifdef ENABLE_PARAMETERS
    #include "session/lane_knobs.h"
    #include "session/function_knob.h"
    #include "session/parameter_knob.h"
#endif
#include "midi/midi_apcmini.h"          // APCMINI_* buttons and colours, needed even when ENABLE_APCMINI is off
#include "midi/midi_apcmini_display.h"

#include "mymenu/menuitems_scale.h"
#include "mymenu/menuitems_notedisplay.h"
#include "mymenu/menuitems_progression.h"
#include "mymenu/menu_arranger.h"
#include "chord_player.h"

#include "behaviours/behaviour_cvoutput.h"

#include "arranger.h"

extern MIDIMatrixManager *midi_matrix_manager;

class VirtualBehaviour_Progression : virtual public VirtualBehaviourBase {
    public:
    source_id_t source_id_chord_octave = -1;
    source_id_t source_id_bass = -1;
    source_id_t source_id_topline = -1;

    uint8_t BASS_CHANNEL = 2,   TOPLINE_CHANNEL = 3;
    uint8_t bass_octave = 2,    topline_octave = 3, chord_octave = 5;

    // Proxy dirty-flag methods to arranger
    virtual bool has_song_changes_to_save() {
        return arranger->has_changes_to_save();
    }
    virtual void mark_song_save_done() {
        arranger->mark_save_done();
    }
    virtual void mark_song_as_modified() {
        arranger->mark_as_modified();
    }

    virtual bool transmits_midi_notes() { return true; }
    virtual bool supports_note_limits() { return true; }

    enum MODE {
        DEGREE,
        QUALITY,
        INVERSION,
        PLAYLIST,
        NUM_MODES
    };

    MODE current_mode = DEGREE;

    ChordPlayer *chord_player = new ChordPlayer(
        [=] (int8_t channel, int8_t note, int8_t velocity) -> void { this->sendNoteOn (note, velocity, channel); },
        [=] (int8_t channel, int8_t note, int8_t velocity) -> void { this->sendNoteOff(note, velocity, channel); },
        [=] (int8_t channel, int8_t note, int8_t velocity) -> void { this->sendNoteOn (note, velocity, BASS_CHANNEL); },
        [=] (int8_t channel, int8_t note, int8_t velocity) -> void { this->sendNoteOff(note, velocity, BASS_CHANNEL); },
        [=] (int8_t channel, int8_t note, int8_t velocity) -> void { this->sendNoteOn (note, velocity, TOPLINE_CHANNEL); },
        [=] (int8_t channel, int8_t note, int8_t velocity) -> void { this->sendNoteOff(note, velocity, TOPLINE_CHANNEL); }
    );

    VirtualBehaviour_Progression() : DeviceBehaviourUltimateBase() {
        this->set_path_segment("progression");

        // a chord change mid-chord (modulation, the second chord in a bar) leaves notes that don't change
        // playing; turned on in the menu as "Retrigger held notes"
        this->chord_player->set_retrigger_held_notes(false);

        // Wire up arranger callbacks
        arranger->on_chord_changed([this](const chord_identity_t& chord, bool requantise) {
            this->chord_arrived(chord, requantise);
        });
    }

    void play_chord(const chord_identity_t &chord, bool requantise) {
        if (chord.degree > 0)
            conductor->set_chord_identity(chord, requantise);
        else
            this->chord_player->stop_chord();

        // play the chord in effect, which includes any degree and inversion modulation
        if (chord.is_valid_chord())
            this->chord_player->play_chord(conductor->get_chord_identity());
    }

    // Session lane lock: Record Arm holds the chord that's playing. The arranger carries on counting
    // bars and sections underneath, so on unlock the lane rejoins the song where it has got to, at the
    // next bar. Locked and frozen are the same here. Not saved with the project.
    LaneLock chord_lock = LaneLock::Unlocked;
    chord_identity_t held_chord;
    bool rejoin_pending = false;
    scale_identity_t last_scale;    // to tell a change of key from a change of chord

    // A change of harmony is replayed at the next clock tick, not when it's announced. Modulation and
    // menus change the harmony from the main loop, but chords arrive from the clock interrupt, and the
    // MIDI matrix's note ledger isn't safe to use from both at once (it gave stuck notes).
    volatile bool replay_pending = false;
    volatile bool replay_key_changed = false;

    // The chord that's sounding, for the APC Mini: its grid column, and whether it's that column's
    // second chord. Follows what's heard, so a held chord stays marked while the song moves on.
    int8_t playing_bar = -1;
    bool playing_second = false;
    bool second_chord_arriving = false;     // set around the second chord's change_chord()

    // Does the song choose the chord? Not if the chord is held, the arranger is off, or no section has a
    // chord in it: then it's the user's own choice.
    bool song_sets_chord() {
        if (
            this->chord_lock != LaneLock::Unlocked
            || !arranger->is_enabled()
        )
            return false;
        for (uint8_t section = 0; section < NUM_SONG_SECTIONS; ++section) {
            const song_section_t &song_section = arranger->song_sections[section];
            for (uint8_t bar = 0; bar < song_section.length && bar < CHORDS_PER_SECTION; ++bar) {
                if (
                    song_section.grid[bar].degree > 0
                    || song_section.grid_second[bar].degree > 0
                )
                    return true;
            }
        }
        return false;
    }

    // Is this setting just the chord the song is playing now? Those are left out of a saved project, so
    // it doesn't depend on when it's saved.
    bool is_playing_chord(ISaveableSettingHost *owner, const char *label) {
        const bool chord_setting = (
                owner == static_cast<ISaveableSettingHost*>(conductor)
                && (
                    strncmp(label, "chord_", 6) == 0            // chord_degree, chord_type, chord_inversion
                    || strncmp(label, "Global chord ", 13) == 0
                )
            )
            || (
                owner == static_cast<ISaveableSettingHost*>(this)
                && strncmp(label, "Held chord ", 11) == 0
            );
        return chord_setting
            && this->song_sets_chord();
    }

    virtual bool supports_lane_lock() override { return true; }
    virtual bool supports_lane_lock_without_freeze() override { return true; }
    virtual LaneLock get_lane_lock() override { return this->chord_lock; }
    virtual void set_lane_lock(LaneLock lock) override {
        const bool was_held = this->chord_lock != LaneLock::Unlocked;
        const bool hold = lock != LaneLock::Unlocked;
        this->chord_lock = lock;
        if (
            was_held
            && !hold
        )
            this->rejoin_pending = true;
        else if (hold)
            this->rejoin_pending = false;
    }

    const chord_identity_t &sounding_chord() const {
        if (this->chord_lock != LaneLock::Unlocked)
            return this->held_chord;
        return conductor->get_chord_identity();
    }

    // Every chord from the arranger comes through here. While held, the held chord is played again
    // instead (each bar ends by stopping the chord).
    void chord_arrived(const chord_identity_t &chord, bool requantise) {
        if (this->chord_lock != LaneLock::Unlocked) {
            if (this->held_chord.is_valid_chord())
                this->chord_player->play_chord(this->held_chord);
            this->replay_pending = false;      // just played, in the current key
            this->replay_key_changed = false;
            return;
        }
        this->rejoin_pending = false;
        this->held_chord = chord;
        this->playing_bar = arranger->current_bar;
        this->playing_second = this->second_chord_arriving;
        this->play_chord(chord, requantise);
        if (chord.is_valid_chord())
            this->held_chord = conductor->get_chord_identity();     // hold what's heard, modulation included
        this->replay_pending = false;          // just played, with the latest harmony
        this->replay_key_changed = false;
    }

    virtual const char *get_label() override {
        return (const char*)"Progression";
    }
    // Session: can go on a lane (session/session_lanes.h)
    virtual LaneRole get_lane_role() override {
        return LaneRole::Generator;
    }

    virtual int getType() override {
        return BehaviourType::virt;
    }

    //virtual void on_tick(uint32_t ticks) override {
    //  //this->process_clocks(ticks);
    //};

    virtual void actualSendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel) override {
        if (channel==BASS_CHANNEL) {
            if (debug) Serial_printf("actualSendNoteOn to bass: channel %i, note %i, velocity %i (source_id_bass=%i)\n", channel, note, velocity, this->source_id_bass);
            note += 12 * bass_octave;
            if(is_valid_note(note)) {
                midi_matrix_manager->processNoteOn(this->source_id_bass, note, velocity); //, 1);
            }
        } else if (channel==TOPLINE_CHANNEL) {
            if (debug) Serial_printf("actualSendNoteOn to topline: channel %i, note %i, velocity %i (source_id_topline=%i)\n", channel, note, velocity, this->source_id_topline);
            note += 12 * topline_octave;
            if(is_valid_note(note)) {
                midi_matrix_manager->processNoteOn(this->source_id_topline, note, velocity); //, 1);
            }
        } else {
            midi_matrix_manager->processNoteOn(this->source_id, note, velocity); //, channel);
            // send the same chord sequence to the second source_id 5 octaves up
            note += 12 * chord_octave;
            if (is_valid_note(note)) {
                midi_matrix_manager->processNoteOn(this->source_id_chord_octave, note, velocity); //, channel);
            }
        }
    }
    virtual void actualSendNoteOff(uint8_t note, uint8_t velocity, uint8_t channel) override {
        if (channel==BASS_CHANNEL) {
            note += 12 * bass_octave;
            if (debug) Serial_printf("actualSendNoteOff to bass: channel %i, note %i, velocity %i\n", channel, note, velocity);
            if(is_valid_note(note)) {
                midi_matrix_manager->processNoteOff(this->source_id_bass, note, velocity); //, 1);
            }
        } else if (channel==TOPLINE_CHANNEL) {
            if (debug) Serial_printf("actualSendNoteOff to topline: channel %i, note %i, velocity %i\n", channel, note, velocity);
            note += 12 * topline_octave;
            if(is_valid_note(note)) {
                midi_matrix_manager->processNoteOff(this->source_id_topline, note, velocity); //, 1);
            }
        } else {
            midi_matrix_manager->processNoteOff(this->source_id, note, velocity, channel);
            // send the same chord sequence to the second source_id 5 octaves up
            note += 12 * chord_octave;
            if (is_valid_note(note)) {
                midi_matrix_manager->processNoteOff(this->source_id_chord_octave, note, velocity); //, channel);
            }
        }
    }

    // degrees should be 1-7; 0 implies no chord, -1 implies 'use global'?
    void set_degree(int8_t degree) {
        arranger->current_chord.degree = degree;
        if (degree>=-1 && degree<PITCHES_PER_SCALE+1) {
            conductor->set_chord_degree(degree);
        } else {
            this->chord_player->stop_chord();
        }
    }

    virtual void setup_saveable_settings() override {
        DeviceBehaviourUltimateBase::setup_saveable_settings();
        register_setting(new VarSetting<uint8_t>("Chord octave",    "Progression", &chord_octave), SL_SCOPE_SCENE | SL_SCOPE_CLIP);
        register_setting(new VarSetting<uint8_t>("Bass octave",     "Progression", &bass_octave), SL_SCOPE_SCENE | SL_SCOPE_CLIP);
        register_setting(new VarSetting<uint8_t>("Topline octave",  "Progression", &topline_octave), SL_SCOPE_SCENE | SL_SCOPE_CLIP);
        register_setting(
            new LSaveableSetting<bool>(
                "Retrigger held notes",
                "Progression",
                nullptr,
                [this](bool retrigger) { this->chord_player->set_retrigger_held_notes(retrigger); },
                [this]() -> bool { return this->chord_player->is_retrigger_held_notes(); }
            ),
            SL_SCOPE_SCENE | SL_SCOPE_CLIP
        );

        // The global key and the chord rate belong to the conductor and the arranger, and are saved with
        // the project there. These copies make them part of the Progression lane's clips (and scenes),
        // so a clip on this lane is a key change. Never saved with the project, so no duplicates.
        register_setting(
            new LSaveableSetting<int>(
                "Key root",
                "Progression",
                nullptr,
                [](int value) { conductor->set_scale_root(static_cast<int8_t>(value)); },
                []() -> int { return conductor->get_scale_root(); }
            ),
            SL_SCOPE_SCENE | SL_SCOPE_CLIP
        );
        register_setting(
            new LSaveableSetting<int>(
                "Key scale",
                "Progression",
                nullptr,
                [](int value) { conductor->set_scale_type(static_cast<scale_index_t>(value)); },
                []() -> int { return conductor->get_scale_type(); }
            ),
            SL_SCOPE_SCENE | SL_SCOPE_CLIP
        );
        register_setting(
            new LSaveableSetting<int>(
                "Chord rate",
                "Progression",
                nullptr,
                [](int value) { arranger->set_progression_cadence(static_cast<Arranger::progression_cadence_t>(value)); },
                []() -> int { return arranger->get_progression_cadence(); }
            ),
            SL_SCOPE_SCENE | SL_SCOPE_CLIP
        );

        // Session lane lock, saved with the project: whether the chord is held, and which chord.
        // Project scope only: clips and scenes never change the lock.
        register_setting(
            new LSaveableSetting<int>(
                "Chord lock",
                "Session lane lock",
                nullptr,
                [this](int lock) {
                    if (
                        lock < static_cast<int>(LaneLock::Unlocked)
                        || lock > static_cast<int>(LaneLock::Locked)
                    )
                        lock = static_cast<int>(LaneLock::Unlocked);
                    this->set_lane_lock(static_cast<LaneLock>(lock));
                },
                [this]() -> int { return static_cast<int>(this->chord_lock); }
            ),
            SL_SCOPE_PROJECT
        );
        register_setting(
            new LSaveableSetting<int>(
                "Held chord degree",
                "Session lane lock",
                nullptr,
                [this](int degree) {
                    this->held_chord.degree = static_cast<int8_t>(degree);
                    // files from before borrowed chords don't say, so start from not borrowed
                    this->held_chord.borrowed_scale = SCALE_GLOBAL;
                },
                [this]() -> int { return this->held_chord.degree; }
            ),
            SL_SCOPE_PROJECT
        );
        register_setting(
            new LSaveableSetting<int>(
                "Held chord type",
                "Session lane lock",
                nullptr,
                [this](int type) {
                    if (
                        type < 0
                        || type >= static_cast<int>(NUMBER_CHORDS)
                    )
                        return;
                    this->held_chord.type = static_cast<CHORD::Type>(type);
                },
                [this]() -> int { return static_cast<int>(this->held_chord.type); }
            ),
            SL_SCOPE_PROJECT
        );
        register_setting(
            new LSaveableSetting<int>(
                "Held chord inversion",
                "Session lane lock",
                nullptr,
                [this](int inversion) { this->held_chord.inversion = static_cast<int8_t>(inversion); },
                [this]() -> int { return this->held_chord.inversion; }
            ),
            SL_SCOPE_PROJECT
        );
        register_setting(       // after the degree, which resets it
            new LSaveableSetting<int>(
                "Held chord borrowed from",
                "Session lane lock",
                nullptr,
                [this](int scale) { this->held_chord.borrowed_scale = static_cast<scale_index_t>(scale); },
                [this]() -> int { return this->held_chord.borrowed_scale; }
            ),
            SL_SCOPE_PROJECT
        );
    }

    #ifdef ENABLE_PARAMETERS
        // Session device-knob page (see docs/session-knobs.md):
        //   Walk · Root · Mode · Rate     the global key (shared by every lane) and the chord rate
        //   Chrd · Bass · Top  · -        the octave of each output
        // Walk steps through keys and modes with the fewest note changes each step. A clip on this lane
        // keeps all of these. Nothing here is held by locking the lane.
        virtual uint8_t get_lane_knob_page_count() override {
            return 1;
        }

        virtual bool get_lane_knob_page(uint8_t index, LaneKnobPage &page) override {
            if (index >= this->get_lane_knob_page_count())
                return false;
            this->build_lane_knobs();
            page = LaneKnobPage();
            page.name = "Harmony";

            LaneKnob *top = &page.knobs[0];
            LaneKnob *bottom = &page.knobs[LaneKnobPage::knobs_per_row];
            place_lane_knob(top[0], this->walk_knob, "Walk");
            place_lane_knob(top[1], this->root_knob, "Root");
            place_lane_knob(top[2], this->mode_knob, "Mode");
            place_lane_knob(top[3], this->rate_knob, "Rate");
            place_lane_knob(bottom[0], this->chord_octave_knob, "Chrd");
            place_lane_knob(bottom[1], this->bass_octave_knob, "Bass");
            place_lane_knob(bottom[2], this->topline_octave_knob, "Top");
            return true;
        }

    private:
        static constexpr int highest_octave = 10;      // as in the menu
        FunctionKnob *chord_octave_knob = nullptr;
        FunctionKnob *bass_octave_knob = nullptr;
        FunctionKnob *topline_octave_knob = nullptr;
        FunctionKnob *rate_knob = nullptr;
        ParameterKnob *walk_knob = nullptr;
        ParameterKnob *root_knob = nullptr;
        ParameterKnob *mode_knob = nullptr;
        bool lane_knobs_built = false;

        static VirtualBehaviour_Progression *progression(void *context) {
            return static_cast<VirtualBehaviour_Progression*>(context);
        }

        static int whole(double value) {
            return static_cast<int>(value + 0.5);
        }

        // The conductor's own key Parameters (midihelpers harmony_walk_parameter.h), so modulation and
        // the menu see the same values.
        ParameterKnob *conductor_knob(const char *label, const char *owner) {
            ParameterList *parameters = conductor->get_parameters();
            if (parameters == nullptr)
                return nullptr;
            for (uint16_t index = 0; index < parameters->size(); ++index) {
                FloatParameter *parameter = parameters->get(index);
                if (strcmp(parameter->label, label) != 0)
                    continue;
                return new ParameterKnob(
                    parameter,
                    parameter->label,
                    owner,
                    whole_number_step(parameter)
                );
            }
            Serial_printf(F("Progression: no conductor parameter '%s' for the knobs\n"), label);
            return nullptr;
        }

        // made on first use, like the other lanes' knobs
        void build_lane_knobs() {
            if (this->lane_knobs_built)
                return;
            this->lane_knobs_built = true;
            const char *owner = this->get_label();

            this->walk_knob = conductor_knob("Harmony walk", "Key");
            this->root_knob = conductor_knob("Root Note", "Key");
            this->mode_knob = conductor_knob("Mode", "Key");
            this->rate_knob = new FunctionKnob(
                "Chord rate",
                owner,
                [](void *) -> double { return arranger->get_progression_cadence(); },
                [](void *, double value) {
                    arranger->set_progression_cadence(static_cast<Arranger::progression_cadence_t>(whole(value)));
                },
                this,
                0,
                Arranger::PROGRESSION_CADENCE_COUNT - 1
            );
            this->rate_knob->formatter = [](double value, char *buffer, size_t capacity) {
                if (whole(value) == Arranger::PROGRESSION_PER_PHRASE) {
                    snprintf(buffer, capacity, "phrase");
                    return;
                }
                snprintf(buffer, capacity, "bar");
            };

            this->chord_octave_knob = new FunctionKnob(
                "Chord octave",
                owner,
                [](void *context) -> double { return progression(context)->chord_octave; },
                [](void *context, double value) { progression(context)->change_chord_octave(whole(value)); },
                this,
                0,
                highest_octave
            );
            this->bass_octave_knob = new FunctionKnob(
                "Bass octave",
                owner,
                [](void *context) -> double { return progression(context)->bass_octave; },
                [](void *context, double value) { progression(context)->change_bass_octave(whole(value)); },
                this,
                0,
                highest_octave
            );
            this->topline_octave_knob = new FunctionKnob(
                "Topline octave",
                owner,
                [](void *context) -> double { return progression(context)->topline_octave; },
                [](void *context, double value) { progression(context)->change_topline_octave(whole(value)); },
                this,
                0,
                highest_octave
            );
        }

        template<typename Knob>
        static void place_lane_knob(LaneKnob &slot, Knob *knob, const char *short_label) {
            if (knob == nullptr)
                return;
            slot = LaneKnob(knob, knob, short_label);
            slot.frozen_with_lane = false;
        }

    public:
    #endif


    // untested, but this should fire the tick before a beat happens; use this to change chords outside of a bar change..
    /*virtual void on_end_beat(int beat_number) override {
        beat_number = BPM_CURRENT_BEAT + 1;
        beat_number %= 4;
        int bar_number = BPM_CURRENT_BAR;
        if (beat_number==BEATS_PER_BAR/2) {
            int found_bars = 0;
            for (int i = 8 ; i > 0 ; i--) {
                int d = 8 - i;
                if (grid[bar_number][i]>0) {
                    Serial.printf(
                        "on_end_beat %2i: Progression starting beat %i: found active degree %i at grid column %i\n", 
                        BPM_CURRENT_BEAT, 
                        beat_number, 
                        d,
                        beat_number
                    );
                    this->set_degree(d+1);
                }
            }
        }
        //}
    }*/

    /*int8_t get_degree_from_grid(int8_t bar_number) {
        //int8_t retval = -1;
        if (debug) Serial_printf("get_degree_from_grid passed bar_number=%2i\n", bar_number);
        return grid[bar_number].degree;
    }*/

    void dump_grid() {
        if (!Serial) return;

        Serial_printf("dump_grid:");
            for (int x = 0 ; x < CHORDS_PER_SECTION ; x++) {
                Serial_printf(
                    "{ %i %i=%5s %i }, ", 
                    arranger->song_sections[arranger->current_section].grid[x].degree, 
                    arranger->song_sections[arranger->current_section].grid[x].type, 
                    chords[arranger->song_sections[arranger->current_section].grid[x].type].label, 
                    arranger->song_sections[arranger->current_section].grid[x].inversion
                );
            }
            Serial_println("]");
        Serial_println("------");
    }

    void set_current_chord(chord_identity_t chord, bool requantise_immediately = true) {
        arranger->current_chord = chord;
        if (chord.degree>0)
            conductor->set_chord_identity(arranger->current_chord, requantise_immediately);
        else
            this->chord_player->stop_chord();
    }

    void move_next_playlist() {
        arranger->move_next_playlist();
    }
    void move_playlist(int8_t pos) {
        arranger->move_playlist(pos);
    }

    // TODO: all this stuff that triggers bar/phrase/etc changes in arranger probably
    // wants moving to the main do_tick call, rather than relying on this behaviour to advance it.
    // TODO: make cadence configurable (so we can trigger on X beats, X bars, phrases, etc..)
    
    virtual void on_phrase(uint32_t phrase_number) override {
        const int8_t queued = arranger->pending_phrase_section;
        arranger->on_phrase(phrase_number);
        #ifdef SESSION_SCENE_CONTEXTS
            if (
                queued >= 0
                && arranger->pending_phrase_section < 0
            )
                session_scene_launched(queued);     // even if it was already the one playing
        #else
            (void)queued;
        #endif
    }

    virtual void on_bar(int bar_number) override {
        if (debug) Serial_printf("on_bar %2i with current_bar %2i\n", bar_number, arranger->current_bar);
        arranger->on_bar(bar_number);
        // unlocked since the last bar, and the arranger didn't send a chord this bar (chords per phrase):
        // play the one the song has got to
        if (this->rejoin_pending) {
            this->rejoin_pending = false;
            if (arranger->is_enabled())
                this->chord_arrived(arranger->current_chord, true);
        }

        if (debug) Serial_printf("=======\non_end_bar %2i (going into bar number %i)\n", BPM_CURRENT_BAR % 8, arranger->current_bar);
        if (debug) dump_grid();
        if (debug) Serial_printf("=======\n");
    }

    virtual void on_tick(uint32_t tick) override {
        this->replay_if_harmony_changed();
        if (this->chord_lock != LaneLock::Unlocked)
            return;     // held: the second chord waits too
        if (!this->second_chord_due(tick))
            return;
        // halfway through the chord, so if this column has a second chord, play it now
        int8_t bar_number = arranger->current_bar;
        if (
            bar_number < 0
            || bar_number >= CHORDS_PER_SECTION
        )
            return;
        if (arranger->song_sections[arranger->current_section].grid_second[bar_number].degree <= 0)
            return;
        if (debug)
            Serial_printf("Triggering second chord for bar %2i\n", bar_number);
        this->second_chord_arriving = true;
        arranger->change_chord(arranger->song_sections[arranger->current_section].grid_second[bar_number]);
        this->second_chord_arriving = false;
    }

    // The second chord comes halfway through the chord: half a bar, or half a phrase at a chord per phrase.
    bool second_chord_due(uint32_t tick) const {
        if (arranger->get_progression_cadence() == Arranger::PROGRESSION_PER_PHRASE)
            return is_bpm_on_half_phrase(tick);
        return is_bpm_on_half_bar(tick);
    }

    virtual void on_end_phrase(uint32_t phrase_number) override {
        if (debug) Serial_printf("on_end_phrase %2i\n", phrase_number);
        int8_t prev_section = arranger->current_section;
        arranger->on_end_phrase(phrase_number);
        if (arranger->current_section != prev_section) {
            this->chord_player->stop_chord();
        }
    }

    // A chord lasts as long as the chord rate: to the end of the bar, or of the phrase. At the end of a
    // phrase on_end_phrase() moves to the next chord, which replaces it.
    virtual void on_end_bar(int bar_number) override {
        if (
            arranger->is_enabled()
            && arranger->get_progression_cadence() == Arranger::PROGRESSION_PER_PHRASE
        )
            return;
        this->chord_player->stop_chord();
    }

    virtual void on_restart() override {
        arranger->on_restart();
    }

    void move_bar(int new_bar) {
        arranger->move_bar(new_bar);
    }

    virtual int8_t get_cell_colour_for(uint8_t x, uint8_t y) {
        if (/*y==0 ||*/ x>=8 || y>=8) return 0;
        if (current_mode==MODE::DEGREE) {
            if (y==0) { // top row: the chord that's sounding, in its grid colour (yellow = second chord)
                if (x != this->playing_bar)
                    return APCMINI_OFF;
                if (this->playing_second)
                    return APCMINI_YELLOW_BLINK;
                return APCMINI_GREEN_BLINK;
            }
            if (arranger->song_sections[arranger->current_section].grid[x].degree == (8-y)) {
                return APCMINI_GREEN;
            } else if (arranger->song_sections[arranger->current_section].grid_second[x].degree == (8-y)) {
                return APCMINI_YELLOW;
            } //else if (arranger->song_sections[arranger->current_section].grid_third[x].degree == (8-y)) {
            //     return APCMINI_RED;
            // }
        } else if (current_mode==MODE::QUALITY) {
            return arranger->song_sections[arranger->current_section].grid[x].type == (7-y);
        } else if (current_mode==MODE::INVERSION) {
            return arranger->song_sections[arranger->current_section].grid[x].inversion == (7-y);
        } else if (current_mode==MODE::PLAYLIST) {
            if (arranger->playlist.entries[x].section == (7-y)) {
                if (arranger->playlist.entries[x].repeats == 2) {
                    return APCMINI_GREEN  + (arranger->playlist_position==x ? 1 : 0);
                } else if (arranger->playlist.entries[x].repeats == 4) {
                    return APCMINI_YELLOW + (arranger->playlist_position==x ? 1 : 0);
                } else if (arranger->playlist.entries[x].repeats == 8) {
                    return APCMINI_RED    + (arranger->playlist_position==x ? 1 : 0);
                }
            }
            return APCMINI_OFF;
        }
        return APCMINI_OFF;
    }

    virtual bool apcmini_press(int inNumber, bool shifted) {
        if (inNumber>=0 && inNumber < NUM_SEQUENCES * APCMINI_DISPLAY_WIDTH) {
            //byte row = (NUM_SEQUENCES-1) - (inNumber / APCMINI_DISPLAY_WIDTH);
            int8_t row = inNumber / APCMINI_DISPLAY_WIDTH;
            int8_t col = inNumber - (row*APCMINI_DISPLAY_WIDTH);

            Serial_printf("apcmini_press(%i, %i) => row=%i, col=%i\n", inNumber, shifted, row, col);
            Serial_flush();

            if (current_mode==MODE::DEGREE) {
                int new_degree = row + 1;
                if (new_degree>0 && new_degree<=PITCHES_PER_SCALE) {
                    if (!shifted) {
                        arranger->song_sections[arranger->current_section].grid[col].degree = new_degree;
                    } else {
                        Serial_printf("Setting second grid degree for col %i to %i\n", col, new_degree);
                        if (arranger->song_sections[arranger->current_section].grid_second[col].degree == new_degree) {
                            // if its already the same degree, deselect it
                            arranger->song_sections[arranger->current_section].grid_second[col].degree = 0;
                        } else {
                            arranger->song_sections[arranger->current_section].grid_second[col].degree = new_degree;
                        }
                    }
                    mark_song_as_modified();
                    return true;
                }
            } else if (current_mode==MODE::QUALITY) {
                int new_quality = row;
                if (new_quality>=0 && new_quality<CHORD::NONE) {
                    arranger->song_sections[arranger->current_section].grid[col].type = (CHORD::Type)new_quality;
                    mark_song_as_modified();
                    return true;
                }
            } else if (current_mode==MODE::INVERSION) {
                int new_inversion = row;
                if (new_inversion>=0 && new_inversion<=MAX_INVERSIONS) {
                    arranger->song_sections[arranger->current_section].grid[col].inversion = new_inversion;
                    mark_song_as_modified();
                    return true;
                }
            } else if (current_mode==MODE::PLAYLIST) {
                if (row>=NUM_SONG_SECTIONS) {
                    return false;
                }
                int8_t original_repeats = arranger->playlist.entries[col].repeats;
                if (arranger->playlist.entries[col].section==row) {
                    arranger->playlist.entries[col].repeats*=2;
                    if (arranger->playlist.entries[col].repeats>16) 
                        arranger->playlist.entries[col].repeats = 2;
                } else {
                    arranger->playlist.entries[col] = { row, arranger->playlist.entries[col].repeats };
                }
                if (arranger->playlist.entries[col].repeats != original_repeats) {
                    mark_song_as_modified();
                }
                return true;
            }
        } else if (inNumber>=APCMINI_BUTTON_CLIP_STOP && inNumber < APCMINI_BUTTON_CLIP_STOP + VirtualBehaviour_Progression::MODE::NUM_MODES) {
            Serial_printf("apcmini_press(%i, %i) => mode=%i\n", inNumber, shifted, inNumber - APCMINI_BUTTON_CLIP_STOP);
            Serial_flush();
            this->current_mode = (VirtualBehaviour_Progression::MODE)(inNumber - APCMINI_BUTTON_CLIP_STOP);
            return true;
            // TODO: replace with a more intuitive way to switch between modes, e.g. long-pressing the first button to switch to degree mode, second button for quality mode, etc., and show the current mode on the screen; this is pretty clunky and not very discoverable
        // } else if (inNumber==APCMINI_BUTTON_UNLABELED_1) {
        //     arranger->set_playback_mode(
        //         arranger->playback_mode==playback_mode_t::LOOP_BAR ?
        //             PlaybackMode::LOOP_SECTION :
        //             PlaybackMode::LOOP_BAR
        //     )
        //     mark_song_as_modified();
        //     return true;
        // } else if (inNumber==APCMINI_BUTTON_UNLABELED_2) {
        //     arranger->advance_playlist = !arranger->advance_playlist;
        //     mark_song_as_modified();
        //     return true;
        } else if (inNumber==APCMINI_BUTTON_LEFT || inNumber==APCMINI_BUTTON_RIGHT) {
            if (current_mode==MODE::DEGREE || current_mode==MODE::QUALITY || current_mode==MODE::INVERSION) {
                if (inNumber==APCMINI_BUTTON_LEFT) {
                    move_bar(arranger->current_bar-1);
                } else {
                    move_bar(arranger->current_bar+1);
                }
                return true;
            } else if (current_mode==MODE::PLAYLIST) {
                if (inNumber==APCMINI_BUTTON_LEFT) {
                    move_playlist(arranger->playlist_position-1);
                } else {
                    move_playlist(arranger->playlist_position+1);
                }
                return true;
            }
        }

        return false;
    }
    virtual bool apcmini_release(int inNumber, bool shifted) {
        //byte row = (NUM_SEQUENCES-1) - (inNumber / APCMINI_DISPLAY_WIDTH);
        //byte col = inNumber - (((8-1)-row)*APCMINI_DISPLAY_WIDTH);
        return false;
    }


    virtual void change_bass_octave(int new_bass_octave) {
        if (new_bass_octave == this->bass_octave)
            return;
        bool was_playing = this->chord_player->is_playing_bass;
        int8_t note = this->chord_player->current_bass_note;
        if (was_playing) {
            this->chord_player->stop_bass_note();
        }
        this->bass_octave = new_bass_octave;
        if (was_playing) {
            this->chord_player->play_bass_note(note, MIDI_MAX_VELOCITY);
        }
    }

    virtual void change_topline_octave(int new_topline_octave) {
        if (new_topline_octave == this->topline_octave)
            return;
        bool was_playing = this->chord_player->is_playing_topline;
        int8_t note = this->chord_player->current_topline_note;
        if (was_playing) {
            this->chord_player->stop_topline_note();
        }
        this->topline_octave = new_topline_octave;
        if (was_playing) {
            this->chord_player->play_topline_note(note, MIDI_MAX_VELOCITY);
        }
    }

    virtual void change_chord_octave(int new_chord_octave) {
        if (new_chord_octave == this->chord_octave)
            return;
        bool was_playing = this->chord_player->is_playing_chord;
        chord_identity_t chord;
        memcpy(&chord, &this->sounding_chord(), sizeof(chord_identity_t));
        if (was_playing) {
            this->chord_player->stop_chord();
        }
        this->chord_octave = new_chord_octave;
        if (was_playing) {
            if (debug) Serial_printf("change_chord_octave(%i): was playing chord %i\n", new_chord_octave, chord.degree);
            this->chord_player->play_chord(chord);
        }
    }


    // Progression builds its chord/bass/topline pitches from the harmony, so it re-issues them
    // itself; the matrix leaves its held notes alone rather than re-quantising them.
    virtual bool regenerates_notes_on_harmony_change() override { return true; }

    // Only notes the change here: it's replayed at the next tick, by replay_if_harmony_changed().
    virtual void on_harmony_changed() override {
        const scale_identity_t &scale = conductor->get_scale_identity();
        const bool key_changed =
            scale.root_note != this->last_scale.root_note
            || scale.scale_number != this->last_scale.scale_number;
        this->last_scale = scale;

        // key first, so a tick in between never sees the replay without it
        if (key_changed)
            this->replay_key_changed = true;
        this->replay_pending = true;
    }

    // Called from on_tick(), in the clock interrupt like the rest of the chord playing.
    void replay_if_harmony_changed() {
        if (!this->replay_pending)
            return;
        const bool key_changed = this->replay_key_changed;
        this->replay_pending = false;
        this->replay_key_changed = false;

        if (!this->chord_player->is_playing_chord)
            return;

        // The global chord can change under us: edited in the menu (which lasts until the arranger's next
        // chord), or modulated. A held chord ignores that, and only follows a change of key.
        if (this->chord_lock != LaneLock::Unlocked) {
            if (!key_changed)
                return;
        } else if (conductor->get_chord_identity().is_valid_chord()) {
            this->held_chord = conductor->get_chord_identity();     // so locking the lane holds what's heard
        } else {
            return;
        }

        const chord_identity_t &chord = this->sounding_chord();
        if (debug) Serial_printf("behaviour_progression#replay_if_harmony_changed: re-playing chord %i\n", chord.degree);
        // play_chord() stops the old chord itself, or only the notes that change (see "Retrigger held notes")
        this->chord_player->play_chord(chord);
    }

    // changes section, but leaves reseting the bar to the caller to deal with (or not)
    virtual void change_section(int section_number) {
        arranger->change_section(section_number);
    }

    // virtual bool save_playlist(int project_number = -1) {
    //     #ifdef ENABLE_SD
    //     if (project_number<0) project_number = project->current_project_number;

    //     LinkedList<String> section_lines = LinkedList<String>();
    //     arranger->playlist.save_project_add_lines(&section_lines);

    //     ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    //         File myFile;

    //         make_project_folders(project_number);

    //         char filename[MAX_FILEPATH] = "";
    //         snprintf(filename, MAX_FILEPATH, FILEPATH_PLAYLIST_FORMAT, project_number);
    //         if (debug) Serial_printf(F("save_playlist(%i) writing to %s\n"), project_number, filename);
    //         if (SD.exists(filename)) {
    //           //Serial.printf(F("%s exists, deleting first\n"), filename); Serial.flush();
    //           SD.remove(filename);
    //           //Serial.println("deleted"); Serial.flush();
    //         }

    //         myFile = SD.open(filename, FILE_WRITE_BEGIN | (uint8_t)O_TRUNC);
    //         if (!myFile) {    
    //           if (debug) Serial_printf(F("Error: couldn't open %s for writing\n"), filename);
    //           //if (irqs_enabled) __enable_irq();
    //           return false;
    //         }
    //         if (debug) { Serial_println("Starting data write.."); Serial_flush(); }

    //         myFile.println(F("; begin playlist"));
    //         for (uint_fast16_t i = 0 ; i < section_lines.size() ; i++) {
    //             myFile.println(section_lines.get(i));
    //         }
    //         myFile.println(F("; end playlist"));
    //         myFile.close();

    //         messages_log_add(String("Saved to project : playlist ") + String(project_number));
    //     }

    //     mark_song_save_done();

    //     return true;
    //     #else
    //     return false;
    //     #endif
    // }

    // virtual bool load_playlist(int project_number = -1) {
    //     #ifdef ENABLE_SD
    //     if (project_number<0) project_number = project->getProjectNumber();

    //     Serial.printf("Progression#load_playlist(%i)\n", project_number);

    //     ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    //         File myFile;

    //         char filename[MAX_FILEPATH] = "";
    //         snprintf(filename, MAX_FILEPATH, FILEPATH_PLAYLIST_FORMAT, project_number);
    //         if (debug) Serial_printf(F("load_playlist(%i) opening %s\n"), project_number, filename);
    //         myFile = SD.open(filename, FILE_READ);
    //         if (!myFile) {
    //             if (debug) Serial_printf(F("Error: Couldn't open %s for reading!\n"), filename);
    //             return false;
    //         }
    //         myFile.setTimeout(0);

    //         String line;
    //         while (line = myFile.readStringUntil('\n')) {
    //             if (line.startsWith(";")) continue;
    //             if (debug) Serial_printf("load_playlist: parsing line %s\n", line.c_str());
    //             arranger->playlist.parse_key_value(line.substring(0, line.indexOf('=')), line.substring(line.indexOf('=')+1));
    //         }
    //         myFile.close();
    //     }

    //     mark_song_save_done();

    //     return true;
    //     #else
    //     return false;
    //     #endif
    // }

    // virtual bool save_section(int section_number = -1, int project_number = -1) {
    //     #ifdef ENABLE_SD
    //     if (section_number<0) section_number = arranger->current_section;
    //     if (project_number<0) project_number = project->getProjectNumber();

    //     LinkedList<String> section_lines = LinkedList<String>();
    //     section_lines.add(String("current_section=")+String(section_number));
    //     if (section_number>=0 && section_number<NUM_SONG_SECTIONS) {
    //         arranger->song_sections[section_number].add_section_add_lines(&section_lines);
    //     }
    //     ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    //         File myFile;

    //         make_project_folders(project_number);

    //         char filename[MAX_FILEPATH] = "";
    //         snprintf(filename, MAX_FILEPATH, FILEPATH_SECTION_FORMAT, project_number, section_number);
    //         if (debug) Serial_printf(F("save_scene(%i, %i) writing to %s\n"), project_number, section_number, filename);
    //         if (SD.exists(filename)) {
    //           //Serial.printf(F("%s exists, deleting first\n"), filename); Serial.flush();
    //           SD.remove(filename);
    //           //Serial.println("deleted"); Serial.flush();
    //         }

    //         myFile = SD.open(filename, FILE_WRITE_BEGIN | (uint8_t)O_TRUNC);
    //         if (!myFile) {    
    //           if (debug) Serial_printf(F("Error: couldn't open %s for writing\n"), filename);
    //           //if (irqs_enabled) __enable_irq();
    //           return false;
    //         }
    //         if (debug) { Serial_println("Starting data write.."); Serial_flush(); }

    //         myFile.println(F("; begin section"));
    //         for (uint_fast16_t i = 0 ; i < section_lines.size() ; i++) {
    //             myFile.println(section_lines.get(i));
    //         }
    //         myFile.println(F("; end section"));
    //         myFile.close();

    //         messages_log_add(String("Saved to project : section ") + String(project_number) + " : " + String(section_number));
    //     }

    //     mark_song_save_done();

    //     return true;
    //     #else
    //     return false;
    //     #endif
    // }


    // virtual bool load_section(int section_number = -1, int project_number = -1) {
    //     #ifdef ENABLE_SD
    //     if (section_number<0) section_number = arranger->current_section;
    //     if (project_number<0) project_number = project->getProjectNumber();

    //     Serial.printf("Progression#load_section(section_number=%i, project_number=%i)\n", section_number, project_number);
    //     //debug = true;

    //     ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    //         File myFile;

    //         char filename[MAX_FILEPATH] = "";
    //         snprintf(filename, MAX_FILEPATH, FILEPATH_SECTION_FORMAT, project_number, section_number);
    //         if (debug) Serial.printf(F("load_section(%i, %i) opening %s\n"), project_number, section_number, filename);
    //         myFile = SD.open(filename, FILE_READ);
    //         if (!myFile) {
    //             if (debug) Serial.printf(F("Error: Couldn't open %s for reading!\n"), filename);
    //             return false;
    //         }
    //         myFile.setTimeout(0);

    //         String line;
    //         while (line = myFile.readStringUntil('\n')) {
    //             if (line.startsWith(";")) continue;
    //             if (debug) Serial.printf("load_section: parsing line %s\n", line.c_str());
    //             arranger->song_sections[section_number].parse_section_line(line.substring(0, line.indexOf('=')), line.substring(line.indexOf('=')+1));
    //         }
    //         myFile.close();
    //     }
    //     //debug = false;

    //     mark_song_save_done();

    //     return true;
    //     #else
    //     return false;
    //     #endif
    // }

    // notify_project_changed: saveloadlib handles bulk project loading of
    // sections+playlist via SL_SCOPE_PROJECT.  Old per-file methods are kept
    // for individual section import/export.
    //
    // Migration: if old-format files exist but the new saveloadlib project
    // file has already been loaded (and presumably contained no arranger data
    // because it was saved before the migration), we detect non-empty old
    // files, load them, and re-save the project so the data is written in the
    // new format.  The old files are left in place for safety.
    // virtual void notify_project_changed(int project_number) override {
    //     #ifdef ENABLE_SD
    //     // Migration must run only after saveloadlib has a valid root/tree,
    //     // otherwise re-save can fail and consume recovery files.
    //     if (SL_ROOT == nullptr || project == nullptr || project->save_tree == nullptr) {
    //         Serial.println("Arranger migration: save tree not ready, skipping migration for now.");
    //         return;
    //     }

    //     // One-time recovery path:
    //     // If normal legacy files are missing but '.migrated' backups exist,
    //     // promote backups back to legacy filenames so they can be imported.
    //     // After import, they are archived as '.restored' to avoid re-triggering.
    //     bool promoted_from_migrated = false;

    //     char filename[MAX_FILEPATH] = "";
    //     snprintf(filename, MAX_FILEPATH, FILEPATH_PLAYLIST_FORMAT, project_number);

    //     if (!SD.exists(filename)) {
    //         char migrated_playlist[MAX_FILEPATH] = "";
    //         snprintf(migrated_playlist, MAX_FILEPATH, FILEPATH_PLAYLIST_FORMAT ".migrated", project_number);
    //         char restored_playlist[MAX_FILEPATH] = "";
    //         snprintf(restored_playlist, MAX_FILEPATH, FILEPATH_PLAYLIST_FORMAT ".restored", project_number);
    //         const char* backup_playlist = nullptr;
    //         if (SD.exists(migrated_playlist)) backup_playlist = migrated_playlist;
    //         else if (SD.exists(restored_playlist)) backup_playlist = restored_playlist;

    //         if (backup_playlist != nullptr) {
    //             if (SD.rename(backup_playlist, filename)) {
    //                 promoted_from_migrated = true;
    //                 Serial.printf("Arranger restore: promoted %s -> %s\n", backup_playlist, filename);
    //             } else {
    //                 Serial.printf("Arranger restore: failed to promote %s -> %s\n", backup_playlist, filename);
    //             }
    //         }
    //     }

    //     for (int i = 0 ; i < NUM_SONG_SECTIONS ; i++) {
    //         char sec_filename[MAX_FILEPATH] = "";
    //         snprintf(sec_filename, MAX_FILEPATH, FILEPATH_SECTION_FORMAT, project_number, i);
    //         if (!SD.exists(sec_filename)) {
    //             char sec_migrated[MAX_FILEPATH] = "";
    //             snprintf(sec_migrated, MAX_FILEPATH, FILEPATH_SECTION_FORMAT ".migrated", project_number, i);
    //             char sec_restored[MAX_FILEPATH] = "";
    //             snprintf(sec_restored, MAX_FILEPATH, FILEPATH_SECTION_FORMAT ".restored", project_number, i);
    //             const char* backup_section = nullptr;
    //             if (SD.exists(sec_migrated)) backup_section = sec_migrated;
    //             else if (SD.exists(sec_restored)) backup_section = sec_restored;

    //             if (backup_section != nullptr) {
    //                 if (SD.rename(backup_section, sec_filename)) {
    //                     promoted_from_migrated = true;
    //                     Serial.printf("Arranger restore: promoted %s -> %s\n", backup_section, sec_filename);
    //                 } else {
    //                     Serial.printf("Arranger restore: failed to promote %s -> %s\n", backup_section, sec_filename);
    //                 }
    //             }
    //         }
    //     }

    //     // Check whether old-format playlist file exists for this project
    //     if (SD.exists(filename)) {
    //         Serial.printf("Arranger migration: found old playlist file %s, importing...\n", filename);
    //         load_playlist(project_number);
    //         for (int i = 0 ; i < NUM_SONG_SECTIONS ; i++) {
    //             char sec_filename[MAX_FILEPATH] = "";
    //             snprintf(sec_filename, MAX_FILEPATH, FILEPATH_SECTION_FORMAT, project_number, i);
    //             if (SD.exists(sec_filename)) {
    //                 Serial.printf("Arranger migration: found old section file %s, importing...\n", sec_filename);
    //                 load_section(i, project_number);
    //             }
    //         }
    //         // Re-save via saveloadlib so data is persisted in the new format
    //         Serial.println("Arranger migration: re-saving project in new format...");
    //         bool save_ok = project->save_project_settings(project_number);

    //         if (!save_ok) {
    //             Serial.println("Arranger migration: save failed; keeping legacy files for retry.");
    //             return;
    //         }

    //         // Rename old files so migration doesn't re-trigger
    //         char newname[MAX_FILEPATH] = "";
    //         snprintf(newname, MAX_FILEPATH, FILEPATH_PLAYLIST_FORMAT ".migrated", project_number);
    //         SD.rename(filename, newname);
    //         Serial.printf("Arranger migration: renamed %s -> %s\n", filename, newname);

    //         // If this migration came from promoted '.migrated' backups,
    //         // archive the re-created '.migrated' files as '.restored' so
    //         // this restore path runs only once.
    //         if (promoted_from_migrated) {
    //             char restored_name[MAX_FILEPATH] = "";
    //             snprintf(restored_name, MAX_FILEPATH, FILEPATH_PLAYLIST_FORMAT ".restored", project_number);
    //             if (SD.exists(restored_name)) SD.remove(restored_name);
    //             if (SD.rename(newname, restored_name)) {
    //                 Serial.printf("Arranger restore: archived %s -> %s\n", newname, restored_name);
    //             } else {
    //                 Serial.printf("Arranger restore: failed to archive %s -> %s\n", newname, restored_name);
    //             }
    //         }

    //         for (int i = 0 ; i < NUM_SONG_SECTIONS ; i++) {
    //             char sec_filename[MAX_FILEPATH] = "";
    //             snprintf(sec_filename, MAX_FILEPATH, FILEPATH_SECTION_FORMAT, project_number, i);
    //             if (SD.exists(sec_filename)) {
    //                 char sec_newname[MAX_FILEPATH] = "";
    //                 snprintf(sec_newname, MAX_FILEPATH, FILEPATH_SECTION_FORMAT ".migrated", project_number, i);
    //                 SD.rename(sec_filename, sec_newname);
    //                 Serial.printf("Arranger migration: renamed %s -> %s\n", sec_filename, sec_newname);

    //                 if (promoted_from_migrated) {
    //                     char sec_restored[MAX_FILEPATH] = "";
    //                     snprintf(sec_restored, MAX_FILEPATH, FILEPATH_SECTION_FORMAT ".restored", project_number, i);
    //                     if (SD.exists(sec_restored)) SD.remove(sec_restored);
    //                     if (SD.rename(sec_newname, sec_restored)) {
    //                         Serial.printf("Arranger restore: archived %s -> %s\n", sec_newname, sec_restored);
    //                     } else {
    //                         Serial.printf("Arranger restore: failed to archive %s -> %s\n", sec_newname, sec_restored);
    //                     }
    //                 }
    //             }
    //         }
    //         Serial.println("Arranger migration: done.");
    //     }
    //     #endif
    // }


    #ifdef ENABLE_SCREEN
        virtual MenuItemList *make_menu_items() override {
            MenuItemList *menuitems = DeviceBehaviourUltimateBase::make_menu_items();

            menu->add_pinned(new ProgressionPinnedMenuItem("Progression"));

            SubMenuItemBar *limit_ranges_bar = new SubMenuItemBar("Octave offsets", true, true);
            // TODO: properly stop chord player or bass/topline when changing octaves
            limit_ranges_bar->add(new LambdaNumberControl<int8_t>(
                "Chord octave", 
                [=] (int8_t octave) -> void { 
                    if(debug) Serial_printf("-----\nchanging chord_octave from %i to %i\n", chord_octave, octave);
                    this->change_chord_octave(octave);
                    if (debug) Serial_printf("done changing chord_octave, now %i\n-----\n", chord_octave);
                },
                [=] () -> int8_t { return this->chord_octave; },
                nullptr,
                0, 10, true, true
            ));
            limit_ranges_bar->add(new LambdaNumberControl<int8_t>(
                "Bass octave", 
                [=] (int8_t octave) -> void { 
                    if(debug) Serial_printf("-----\nchanging bass_octave from %i to %i\n", bass_octave, octave);
                    this->change_bass_octave(octave);
                    if (debug) Serial_printf("done changing bass_octave, now %i\n-----\n", bass_octave);
                },
                [=] () -> int8_t { return this->bass_octave; },
                nullptr,
                0, 10, true, true
            ));
            limit_ranges_bar->add(new LambdaNumberControl<int8_t>(
                "Topline octave", 
                [=] (int8_t octave) -> void { 
                    if(debug) Serial_printf("-----\nchanging topline_octave from %i to %i\n", topline_octave, octave);
                    this->change_topline_octave(octave);
                    if(debug) Serial_printf("changing topline_octave from %i to %i\n-----\n", topline_octave, octave);
                },
                [=] () -> int8_t { return this->topline_octave; },
                nullptr,
                0, 10, true, true
            ));
            menuitems->add(limit_ranges_bar);

            // off: when the chord changes while it's playing, notes that are in both chords keep playing
            menuitems->add(new LambdaToggleControl(
                "Retrigger held notes",
                [=](bool retrigger) -> void { this->chord_player->set_retrigger_held_notes(retrigger); },
                [=]() -> bool { return this->chord_player->is_retrigger_held_notes(); }
            ));

            //this->sequencer->make_menu_items(menu, true);
            //this->output_processor->create_menu_items(true);

            // todo: this was cribbed from menu.cpp setup_menu_midi() -- can probably re-use the same controls here to save some memory!
            LambdaScaleMenuItemBar *global_quantise_bar = new LambdaScaleMenuItemBar(
                "Global Scale", 
                [=](scale_index_t scale) -> void { conductor->set_scale_type(scale); }, 
                [=]() -> scale_index_t { return conductor->get_scale_type(); },
                [=](int8_t scale_root) -> void { conductor->set_scale_root(scale_root); },
                [=]() -> int8_t { return conductor->get_scale_root(); },
                false, true, true
            );
            global_quantise_bar->add(new LambdaQuantiseModeControl(
                "Quant",
                [=](int8_t v) -> void { conductor->set_global_quantise_mode((quantise_mode_t)constrain((int)v, (int)QUANTISE_MODE_NONE, (int)QUANTISE_MODE_CHORD)); },
                [=]() -> int8_t { return (int8_t)conductor->get_global_quantise_mode(); }
            ));
            menuitems->add(global_quantise_bar);

            LambdaChordSubMenuItemBar *global_chord_bar = new LambdaChordSubMenuItemBar(
                "Global Chord", 
                [=](int8_t degree) -> void { conductor->set_chord_degree(degree); },
                [=]() -> int8_t { return conductor->get_chord_degree(); },
                [=](CHORD::Type chord_type) -> void { conductor->set_chord_type(chord_type); }, 
                [=]() -> CHORD::Type { return conductor->get_chord_type(); },
                [=](int8_t inversion) -> void { conductor->set_chord_inversion(inversion); },
                [=]() -> int8_t { return conductor->get_chord_inversion(); },
                false, true, true
            );
            global_chord_bar->add_borrowed_control(
                [=](scale_index_t scale) -> void { conductor->set_chord_borrowed_scale(scale); },
                [=]() -> scale_index_t { return conductor->get_chord_borrowed_scale(); }
            );
            // global_chord_bar->add(new LambdaToggleControl("Quantise",
            //     [=](bool v) -> void { conductor->set_global_quantise_chord_on(v); },
            //     [=]() -> bool { return conductor->is_global_quantise_chord_on(); }
            // ));
            menuitems->add(global_chord_bar);

            //chord_player->make_menu_items(menuitems);

            // SubMenuItemBar *bar = new SubMenuItemBar("Chord controller", true, true);
            
            /*menuitems->add(new LambdaScaleMenuItemBar(
                "Chord controller", 
                [=] (scale_index_t s) -> void { chord_player->set_scale(s); },
                [=] (void) -> scale_index_t { return chord_player->get_scale(); },
                [=] (int8_t) -> void { chord_player_}
            ));*/

            // bar->add(new LambdaToggleControl("Advance bar", 
            //     [=] (bool v) -> void { this->advance_progression_bar = v; mark_song_as_modified();},
            //     [=] (void) -> bool { return this->advance_progression_bar; }
            // ));
            // bar->add(new LambdaToggleControl("Advance playlist", 
            //     [=] (bool v) -> void { this->advance_progression_playlist = v; mark_song_as_modified();},
            //     [=] (void) -> bool { return this->advance_progression_playlist; }
            // ));
            // menuitems->add(bar);

            menuitems->add(new NoteDisplay("Progression notes", &this->note_tracker));
            menuitems->add(new NoteHarmonyDisplay(
                (const char*)"Progression harmony",
                &conductor->global_scale_identity.scale_number, 
                &conductor->global_scale_identity.root_note, 
                &this->note_tracker,
                &conductor->global_quantise_mode
            ));

            SubMenuItemBar *section_bar = new SubMenuItemBar("Section", true, true);
            section_bar->add(new LambdaNumberControl<int8_t>(
                "PlaylistPos", 
                [=] (int8_t pos) -> void { move_playlist(pos); },
                [=] () -> int8_t { return arranger->playlist_position; },
                nullptr
            ));
            section_bar->add(new LambdaNumberControl<int8_t>(
                "Section", 
                [=] (int8_t section) -> void { change_section(section); },
                [=] () -> int8_t { return arranger->current_section; },
                nullptr,
                0, 
                NUM_SONG_SECTIONS-1, 
                true, 
                false
            ));
            section_bar->add(new LambdaNumberControl<int8_t>(
                "Queued phrase",
                [=] (int8_t section) -> void {
                    if (section < 0) scene_cancel();
                    else scene_queue(section);
                },
                [=] () -> int8_t { return scene_queued(); },
                nullptr,
                -1,
                NUM_SONG_SECTIONS - 1,
                true,
                false
            ));
            section_bar->add(new NumberControl<int8_t>("Plays", &arranger->current_section_plays, 0, 8, true, true));
            menuitems->add(section_bar);

            /*
            // test menu items to test generating new scales
            menuitems->add(new LambdaActionItem("Generate new scale", [=] () -> void {
                Serial.printf("Testing 'Major' scale 'w w h w w w h'...\n");
                const scale_pattern_t scale_pattern = *make_scale_pattern_t_from_string("w w h w w w h", "Major");
                for (int i = 0 ; i < PITCHES_PER_SCALE ; i++) {
                    Serial.printf("Creating scale with rotation %i\n", i);
                    //const scale_t scale = { "Major", scale_pattern, i};
                    const scale_t scale = *make_scale_t_from_pattern(&scale_pattern, "test", i);
                    print_scale(0, scale);    
                }

                Serial.printf("Testing 'test4' scale 'h h h h h h h'...\n");
                scale_pattern_t scale_pattern_test = *make_scale_pattern_t_from_string("h h h h h h h", "Invalid scale");
                scale_t scale = { "test4", &scale_pattern_test, 0};
                print_scale(0, scale);

                Serial.printf("Testing 'test5' scale 'Lydian.aug' rotated 2...\n");
                //const scale_pattern_t *scale_pattern_test2 = make_scale_pattern_t_from_string("w w w w w w w", "Invalid scale");
                const scale_t scale2 = *make_scale_t_from_pattern(scale_patterns[1], "??Lydian.aug", 2);
                print_scale(0, scale2);
                
            }));
            */

            // test menu item to output all scales
            menuitems->add(new LambdaActionItem("Output all scales", [=] () -> void {
                dump_all_scales();
            }));

            // test menu item to output all chords in the current scale
            menuitems->add(new LambdaActionItem("Output chords", [=] () -> void {
                dump_all_chords();
            }));

            // test menu item to output all scales and all chords
            menuitems->add(new LambdaActionItem("Output all scales and chords", [=] () -> void {
                dump_all_scales_and_chords();
            }));

            menuitems->add(new ToggleControl<bool>("Debug", &this->debug));

            arranger_make_menu_items(menu, false, true, this->colour
                // ,
                // [=]() -> void { this->save_playlist(); },
                // [=]() -> void { this->load_playlist(); }
            );

            return menuitems;
        }

    #endif
};

extern VirtualBehaviour_Progression *behaviour_progression;

#endif
