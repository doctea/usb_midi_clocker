#ifndef BEHAVIOUR_MIDIBASS__INCLUDED
#define BEHAVIOUR_MIDIBASS__INCLUDED

#include <shared_debug.h>
#include "behaviour_base.h"
#include "midi/midi_mapper_matrix_manager.h"

#include "midi_helpers.h"

#ifdef ENABLE_PARAMETERS
    #include "session/lane_knobs.h"
    #include "session/function_knob.h"
    #include "session/note_limit_knobs.h"
#endif

// TODO: rename this into DroneBehaviour or something
class MIDIBassBehaviour : virtual public DeviceBehaviourUltimateBase {
    public:

        virtual bool transmits_midi_notes() override { return true; }
        virtual bool supports_note_limits() { return true; }

        bool new_bar = true;        // reset on new bar, so that we can pick up only the first note played
        bool drone_enabled = false; // whether or not drone is enabled
        int8_t last_drone_note = NOTE_OFF;   // note that we should drone on
        byte drone_channel = 0;     // channel that we should drone on

        int8_t machinegun = 0;
        int8_t machinegun_current_note = NOTE_OFF;  // exact pitch sent to device (incl. TUNING_OFFSET), so the kill always matches
        uint8_t machinegun_channel = 0;
        int8_t held_source_note = NOTE_OFF;         // pitch as received, used to match the incoming note off
        int8_t held_output_note = NOTE_OFF;         // resolved pitch to retrigger while held_source_note is held
        uint8_t held_channel = 0;

        void set_machinegun(int8_t value) {
            this->machinegun = value;
            if (!machinegun)
                kill_machinegun_note();
        }
        int8_t get_machinegun() {
            return this->machinegun;
        }

        virtual bool is_drone() {
            return drone_enabled;
        }
        virtual void set_drone(bool value) {
            if (this->drone_enabled && !value && this->last_drone_note>=0) {
                // turning drone off and there is a note to kill
                //if (this->debug) Serial.println(F("set_drone setting drone_enabled off - calling kill_drone_note!"));
                this->kill_drone_note();
            } else if (!this->drone_enabled && value) {
                // turning drone on
                // should kill any (non-drone) notes that we have playing... except thats handled by the MIDIOutputWrapper that's wrapped around this behaviour, rather than the output that this is connected to.  
                // hmmm.  so, how do we untangle this?  should DeviceBehaviours be subclasses of MIDIOutputWrapper too?
                    // TODO: yeah this ugly af kludge should work for now
                    //if (this->target_id == -1)     // at least cache it
                    //    target_id = midi_matrix_manager->get_target_id_for_handle("S3 : Neutron : ch 4");
                if (this->target_id == -1)
                    Serial_printf(F("WARNING: MIDIBassBehaviour#set_drone has target_id of -1 in %s!\n"), this->get_label());
                midi_matrix_manager->stop_all_notes_for_target(this->target_id);
            }
            this->drone_enabled = value;
        }
        virtual int8_t get_drone_note() {
            return this->last_drone_note;
        }

        virtual void kill_drone_note() {            
            if (is_valid_note(last_drone_note)) {
                if (this->debug) Serial_printf(F("\t\tkill_drone_note(%i, %i, %i)>>>>\n"), last_drone_note, 0, drone_channel);
                // raw send: routed drone notes aren't in note_tracker, so the tracked sendNoteOff would drop it
                this->actualSendNoteOff(last_drone_note + this->TUNING_OFFSET, MIDI_MIN_VELOCITY, drone_channel);
                if (this->current_transposed_note == last_drone_note && this->current_channel == drone_channel)
                    this->current_transposed_note = NOTE_OFF;
                if (this->debug) Serial_printf(F("\t\t<<<< after kill_drone_note(%i, %i, %i)\n"), last_drone_note, 0, drone_channel);
            }
            last_drone_note = NOTE_OFF;
            if (machinegun>0)
                kill_machinegun_note();
        }
        virtual void send_drone_note() {
            //DeviceBehaviourSerialBase::sendNoteOff(last_drone_note, 0, drone_channel);
            if (is_valid_note(last_drone_note)) {
                if (this->debug) Serial_printf(F("\t\tsend_drone_note sending (p=%s, v=%i, c=%i)\n"), get_note_name_c(last_drone_note), 127, drone_channel);
                RoutedNoteDispatchScope scope(*this);
                DeviceBehaviourUltimateBase::sendNoteOn(last_drone_note, MIDI_MAX_VELOCITY, drone_channel);
            }
        }

        virtual void killCurrentNote() override {
            this->kill_drone_note();
            this->kill_machinegun_note();
            held_source_note = held_output_note = NOTE_OFF;
            DeviceBehaviourUltimateBase::killCurrentNote();
        }

        // midibassproxy drone works, but machinegun doesn't, if we use on_tick here
        //virtual void on_tick(uint32_t ticks) override {
        virtual void on_pre_clock(uint32_t ticks) override {    // both drone and machinegun seem to work if we do on_pre_clock here?
            //MIDIOutputWrapper *wrapper = midi_matrix_manager->get_target_for_id(this->target_id);
            int8_t note;
            uint8_t channel;
            if (is_valid_note(last_drone_note)) {
                note = last_drone_note;
                channel = drone_channel;
            } else {
                note = held_output_note;
                channel = held_channel;
            }
            if (machinegun && is_valid_note(note)) {
                int div = machinegun;
                int qt = ticks % PPQN;
                int vel = MIDI_MAX_VELOCITY; //constrain(64+(127/qt), 64, 127);   // todo: add some clever velocity stuff here?
                if ((qt+1) % (PPQN/div) == 0) {
                    if (debug) Serial_printf("%s:\tqt %i means should kill the note %s?\n", this->get_label(), qt, get_note_name_c(note));
                    kill_machinegun_note();
                } else if (qt % (PPQN/div)==0) {
                    if (debug) Serial_printf("%s:\tqt %i means should start the note %s?\n", this->get_label(), qt, get_note_name_c(note));
                    kill_machinegun_note();
                    int8_t output_note = note + this->TUNING_OFFSET;
                    if (!is_valid_note(output_note)) return;
                    // raw send: pitch is already resolved, and must not disturb note_tracker/current_transposed_note
                    this->actualSendNoteOn(output_note, vel, channel);
                    this->machinegun_current_note = output_note;
                    this->machinegun_channel = channel;
                }
            }
        }

        virtual void on_bar_prepare(int bar) override {
            if (is_valid_note(last_drone_note))
                this->kill_drone_note();
            new_bar = true;
        }
        virtual void on_end_bar(int bar) override {
            if (this->debug) Serial_printf(F("%s#on_end_bar!\n"), this->get_label());
            if (drone_enabled && is_valid_note(last_drone_note)) {
                if (debug) Serial_printf("%s#on_end_bar(%i) doing kill_drone_note() for\t %i\n", this->get_label(), bar, last_drone_note);
                this->kill_drone_note();
            }
            if (machinegun > 0 && is_valid_note(this->machinegun_current_note)) {
                if (debug) Serial_printf("%s#on_end_bar(%i) doing kill_machinegun_note() for\t %i\n", this->get_label(), bar, machinegun_current_note);
                this->kill_machinegun_note();
            }
        }

        virtual void kill_machinegun_note() {
            if (!is_valid_note(this->machinegun_current_note)) {
                if (this->debug) Serial_printf("%s#kill_machinegun_note(): machinegun_current_note %i is not valid, ignoring!\n", this->get_label(), this->machinegun_current_note);
                return;
            }

            if (this->debug) Serial_printf("%s#kill_machinegun_note(): note is %s, killing!\n", this->get_label(), get_note_name_c(this->machinegun_current_note));
            this->actualSendNoteOff(this->machinegun_current_note, MIDI_MIN_VELOCITY, this->machinegun_channel);
            this->machinegun_current_note = NOTE_OFF;
        }

        // When note limits change, the matrix migrates held routed notes by sending resolved
        // pitches straight to the device, bypassing sendNoteOn/Off below. In drone mode the
        // routed notes were never played (the drone owns the one sounding note), so report
        // them as not emitted and the migration leaves them alone.
        virtual routed_note_output_t resolve_routed_note_output(uint8_t note, uint8_t channel) override {
            if (drone_enabled)
                return routed_note_output_t{};
            return DeviceBehaviourUltimateBase::resolve_routed_note_output(note, channel);
        }
        // Outside drone mode, keep the held/machinegun note in step with a migrated note.
        virtual void send_resolved_routed_note_off(uint8_t note, uint8_t velocity, uint8_t channel) override {
            DeviceBehaviourUltimateBase::send_resolved_routed_note_off(note, velocity, channel);
            if (is_valid_note(held_output_note) && note == held_output_note + this->TUNING_OFFSET) {
                kill_machinegun_note();
                held_output_note = NOTE_OFF;
            }
        }
        virtual void send_resolved_routed_note_on(uint8_t note, uint8_t velocity, uint8_t channel) override {
            DeviceBehaviourUltimateBase::send_resolved_routed_note_on(note, velocity, channel);
            // the migration releases all changed notes before restarting them, so a held source
            // note without an output is the one being moved
            if (is_valid_note(held_source_note) && !is_valid_note(held_output_note)) {
                held_output_note = note - this->TUNING_OFFSET;
                held_channel = channel;
                if (this->machinegun) {
                    this->machinegun_current_note = note;
                    this->machinegun_channel = channel;
                }
            }
        }

        virtual void sendNoteOn(byte pitch, byte velocity, byte channel = 0) override {
            if (this->debug) Serial_printf("%s#sendNoteOn\t(p=%3s,\tv=%3i,\tc=%2i)\n", this->get_label(), get_note_name_c(pitch), velocity, channel);

            if (drone_enabled) {
                // do drone stuff
                //if (this->debug) Serial.printf(F("DeviceBehaviour_Neutron#sendNoteOn in DRONE mode!\n"));
                pitch = apply_note_limits(pitch, this->getLowestNoteMode(), this->getHighestNoteMode(), get_effective_lowest_note(), get_effective_highest_note());
                if (!is_valid_note(pitch))
                    return;

                if (!is_valid_note(last_drone_note) && new_bar) {
                    if (this->machinegun) {
                        kill_machinegun_note();
                        this->machinegun_current_note = pitch + this->TUNING_OFFSET;
                        this->machinegun_channel = channel;
                    }
                    last_drone_note = pitch;
                    //if (this->debug) Serial.printf(F("\tDeviceBehaviour_Neutron#sendNoteOn(%i, %i, %i) got new last_drone_note: %i\n"), pitch, velocity, channel, last_drone_note);
                    new_bar = false;
                    drone_channel = channel;
                    this->send_drone_note();
                }
            } else {
                // only one machinegun note is ever owned, so release any previous one before it is forgotten
                if (this->machinegun)
                    kill_machinegun_note();
                this->current_transposed_note = NOTE_OFF;
                DeviceBehaviourUltimateBase::sendNoteOn(pitch, velocity, channel);
                if (is_valid_note(this->current_transposed_note)) {
                    held_source_note = pitch;
                    held_output_note = this->current_transposed_note;
                    held_channel = channel;
                    if (this->machinegun) {
                        this->machinegun_current_note = held_output_note + this->TUNING_OFFSET;
                        this->machinegun_channel = channel;
                    }
                }
            }
        }

        virtual void sendNoteOff(byte pitch, byte velocity, byte channel = 0) override {
            if (drone_enabled) {
                //
                pitch = apply_note_limits(pitch, this->getLowestNoteMode(), this->getHighestNoteMode(), get_effective_lowest_note(), get_effective_highest_note());
                if (!is_valid_note(last_drone_note) && machinegun>0 && pitch + this->TUNING_OFFSET == this->machinegun_current_note)
                    kill_machinegun_note();
            } else {
                DeviceBehaviourUltimateBase::sendNoteOff(pitch, velocity, channel);
                if (pitch == held_source_note) {
                    // explicit kill: the base note off recalculates pitch, which may differ if limits/offset changed while held
                    kill_machinegun_note();
                    held_source_note = NOTE_OFF;
                    held_output_note = NOTE_OFF;
                }
            }
        }

        virtual void setup_saveable_settings() override {
            // mixin: register only own settings; concrete class calls DeviceBehaviourUltimateBase::setup_saveable_settings() first
            register_setting(new LSaveableSetting<bool>(   "drone",      "MIDI Bass", &this->drone_enabled, [=](bool v)    { this->set_drone(v); },      [=]() -> bool    { return this->is_drone(); }), SL_SCOPE_SCENE | SL_SCOPE_CLIP);
            register_setting(new LSaveableSetting<int8_t>( "machinegun", "MIDI Bass", &this->machinegun,    [=](int8_t v)  { this->set_machinegun(v); }, [=]() -> int8_t  { return this->get_machinegun(); }), SL_SCOPE_SCENE | SL_SCOPE_CLIP);
        }

        #ifdef ENABLE_SCREEN
            virtual MenuItemList *make_menu_items() override;
        #endif

        #ifdef ENABLE_PARAMETERS
            // Session device-knob page (see docs/session-knobs.md):
            //   Low · High · Mode · -
            //   Drone · MGun · - · -
            // Nothing here generates material, so freezing the lane holds none of these.
            virtual uint8_t get_lane_knob_page_count() override {
                return 1;
            }

            virtual bool get_lane_knob_page(uint8_t index, LaneKnobPage &page) override {
                if (index >= this->get_lane_knob_page_count())
                    return false;
                this->build_lane_knobs();
                page = LaneKnobPage();
                page.name = "Notes";

                LaneKnob *top = &page.knobs[0];
                LaneKnob *bottom = &page.knobs[LaneKnobPage::knobs_per_row];
                this->note_limit_knobs.place(top);
                place_lane_knob(bottom[0], this->drone_knob, "Dron");
                place_lane_knob(bottom[1], this->machinegun_knob, "MGun");
                return true;
            }

        private:
            NoteLimitKnobs note_limit_knobs;
            FunctionKnob *drone_knob = nullptr;
            FunctionKnob *machinegun_knob = nullptr;
            bool lane_knobs_built = false;

            // Parameters exist once setup is done, so the knobs are made on first use.
            void build_lane_knobs() {
                if (this->lane_knobs_built)
                    return;
                this->lane_knobs_built = true;

                const char *owner = this->get_label();
                this->note_limit_knobs.build(this, this->get_parameters(), owner);

                this->drone_knob = new FunctionKnob(
                    "Drone",
                    owner,
                    [](void *context) -> double {
                        if (static_cast<MIDIBassBehaviour*>(context)->is_drone())
                            return 1;
                        return 0;
                    },
                    [](void *context, double value) {
                        static_cast<MIDIBassBehaviour*>(context)->set_drone(value >= 0.5);
                    },
                    this,
                    0,
                    1
                );
                this->drone_knob->formatter = [](double value, char *buffer, size_t capacity) {
                    if (value >= 0.5)
                        snprintf(buffer, capacity, "on");
                    else
                        snprintf(buffer, capacity, "off");
                };

                // 0 = off, N = retrigger the held or droned note N times per beat (as in the menu)
                this->machinegun_knob = new FunctionKnob(
                    "Machinegun",
                    owner,
                    [](void *context) -> double {
                        return static_cast<MIDIBassBehaviour*>(context)->get_machinegun();
                    },
                    [](void *context, double value) {
                        static_cast<MIDIBassBehaviour*>(context)->set_machinegun(static_cast<int8_t>(value + 0.5));
                    },
                    this,
                    0,
                    4
                );
                this->machinegun_knob->formatter = [](double value, char *buffer, size_t capacity) {
                    const int retriggers = static_cast<int>(value + 0.5);
                    if (retriggers <= 0)
                        snprintf(buffer, capacity, "off");
                    else
                        snprintf(buffer, capacity, "%i per beat", retriggers);
                };
            }

            static void place_lane_knob(LaneKnob &slot, FunctionKnob *knob, const char *short_label) {
                if (knob == nullptr)
                    return;
                slot = LaneKnob(knob, knob, short_label);
                slot.frozen_with_lane = false;
            }

        public:
        #endif


};

#endif