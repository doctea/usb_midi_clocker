#ifndef BEHAVIOUR_BEATSTEP__INCLUDED
#define BEHAVIOUR_BEATSTEP__INCLUDED

#include <Arduino.h>

#include "Config.h"

#ifdef ENABLE_BEATSTEP

#include "behaviours/behaviour_base_usb.h"
#include "behaviours/behaviour_clocked.h"

#include "usb/multi_usb_handlers.h"

extern MIDIOutputWrapper *beatstep_output;

void beatstep_handle_note_on(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity);
void beatstep_handle_note_off(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity);
void beatstep_handle_sysex(const uint8_t *data, uint16_t length, bool complete);
void beatstep_handle_control_change(uint8_t inChannel, uint8_t inNumber, uint8_t inValue);

#ifdef ENABLE_BEATSTEP_2
    void beatstep_2_handle_note_on(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity);
    void beatstep_2_handle_note_off(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity);
    void beatstep_2_handle_sysex(const uint8_t *data, uint16_t length, bool complete);
    void beatstep_2_handle_control_change(uint8_t inChannel, uint8_t inNumber, uint8_t inValue);
#endif

/*
Patched BeatStep firmware (1.2.0.3 + "cc16" patch) control protocol, all on MIDI channel 16:
    host -> BeatStep
        CC 20-35   step 1-16 note
        CC 36-51   step 1-16 on (>0) / off (0)
        CC 52+p    sequencer parameter p (0, 2-12) = raw SysEx 0x50 value
        CC 65      (v6) move the playhead to step 0-15
        CC 117     version query            -> BeatStep replies CC 117 = patch version
        CC 118     notifications on (>=64)  -> BeatStep sends full state, then every change
        CC 119     bulk SysEx dump (3 messages in 'set' format)
        PC 0-15    recall memory 1-16
    BeatStep -> host
        the same CC numbers, reporting current values (step on/off as 0/127)
        (v6) CC 65 playhead 0-15 while playing, CC 66 loaded memory 1-16,
             CC 67 transport (127 playing / 0 stopped), CC 68 sync (127 external / 0 internal)
        (v8) CC 69 the step that sounds, 0-15, after direction is applied; sent straight
             after every CC 65, even when the same step sounds again
With stock firmware nothing answers CC 117. Nexus6 then only sends it clock and takes its notes: settings,
memory recall and step edits need the patched firmware. Build with ENABLE_BEATSTEP_STOCK_FIRMWARE (Config.h)
to send those to stock firmware as SysEx instead, and to hold changes until the phrase ends ("Quantise").
See docs/BEATSTEP_PATCHED_FIRMWARE.md.
*/
#define BEATSTEP_CTRL_CHANNEL       16
#define BEATSTEP_CC_STEP_NOTE       20
#define BEATSTEP_CC_STEP_ON         36
#define BEATSTEP_CC_SEQ_PARAM       52
#define BEATSTEP_CC_PLAYHEAD        65
#define BEATSTEP_CC_MEMORY          66
#define BEATSTEP_CC_TRANSPORT       67
#define BEATSTEP_CC_SYNC            68
#define BEATSTEP_CC_SOUNDING        69
#define BEATSTEP_CC_ROTATION        70      // in/out: rotation from home, 0..length-1
#define BEATSTEP_CC_ROTATE_BY       71      // in only: 1-63 right by n, 65-127 left by 128-n
#define BEATSTEP_CC_WINDOW_START    72      // in/out: the step playback starts from, 0-15
#define BEATSTEP_CC_CHANGE_MODE     73      // in/out: how a step size / length change applies (BEATSTEP_CHANGE_MODE_*)
#define BEATSTEP_CC_CHANGE_TIMING   74      // in/out: when it applies (BEATSTEP_CHANGE_TIMING_*)
#define BEATSTEP_CC_BAR_SYNC        75      // in only: the next clock is the first beat of a bar
#define BEATSTEP_CC_CHANGE_PENDING  76      // out only: 127 while a change waits, 0 when it has applied
#define BEATSTEP_CC_VERSION         117
#define BEATSTEP_CC_NOTIFY          118
#define BEATSTEP_CC_DUMP            119
#define BEATSTEP_NUM_SEQ_PARAMS     13
#define BEATSTEP_NUM_STEPS          16
#define BEATSTEP_PATCH_VERSION_PLAYHEAD 6   // first patch version with CC 65-68
#define BEATSTEP_PATCH_VERSION_SOUNDING 8   // first patch version with CC 69
#define BEATSTEP_PATCH_VERSION_ROTATE   9   // first patch version with CC 70-72
#define BEATSTEP_ROTATE_BY_MAXIMUM      63  // the most CC 71 moves in one message
#define BEATSTEP_PATCH_VERSION_PHASE_LOCK 10    // first patch version with CC 73-76

// how the BeatStep applies a step size or pattern length change (patch v10, CC 73)
#define BEATSTEP_CHANGE_MODE_RESTART    0   // step 1 starts on the change
#define BEATSTEP_CHANGE_MODE_PHASE_LOCK 1   // carries on where it would be had it always run that way since Start
#define BEATSTEP_CHANGE_MODE_KEEP_STEP  2   // the next step starts on the change, at the new rate
#define BEATSTEP_CHANGE_MODE_MAXIMUM    2

// when it applies (patch v10, CC 74)
#define BEATSTEP_CHANGE_TIMING_STEP     0   // at the end of the current step
#define BEATSTEP_CHANGE_TIMING_BEAT     1
#define BEATSTEP_CHANGE_TIMING_BAR      2
#define BEATSTEP_CHANGE_TIMING_PATTERN  3   // when the pattern wraps
#define BEATSTEP_CHANGE_TIMING_4_BARS   4
#define BEATSTEP_CHANGE_TIMING_8_BARS   5
#define BEATSTEP_CHANGE_TIMING_MAXIMUM  5

#define BEATSTEP_PROBE_DELAY_MS     250     // after USB connect, before the first probe
#define BEATSTEP_PROBE_INTERVAL_MS  150
#define BEATSTEP_PROBE_ATTEMPTS     5       // no answer after this many -> stock firmware
#define BEATSTEP_REPROBE_INTERVAL_MS 2000   // a BeatStep that has answered before is probed slowly for as long as it takes
#define BEATSTEP_HEARTBEAT_MS       3000
#define BEATSTEP_HEARTBEAT_TIMEOUT  500
#define BEATSTEP_HEARTBEAT_MISSES   2       // consecutive misses -> re-handshake

#define BEATSTEP_PATTERN_LENGTH_MINIMUM 1
#define BEATSTEP_PATTERN_LENGTH_MAXIMUM 16

// Step size: (0=1/4, 1=1/8, 2=1/16, 3=1/32)
#define BEATSTEP_PATTERN_STEP_SIZE_MINIMUM 0
#define BEATSTEP_PATTERN_STEP_SIZE_MAXIMUM 3

#define BEATSTEP_GLOBAL         0x50

#define BEATSTEP_TRANSPOSE      0x02
#define BEATSTEP_DIRECTION      0x04
#define BEATSTEP_STEP_SIZE      0x05
#define BEATSTEP_PATTERN_LENGTH 0x06
#define BEATSTEP_SWING          0x07
#define BEATSTEP_GATE           0x08
#define BEATSTEP_LEGATO         0x09

// the ranges the firmware accepts; it ignores anything outside them
#define BEATSTEP_SWING_MINIMUM  0x32
#define BEATSTEP_SWING_MAXIMUM  0x4b
#define BEATSTEP_GATE_MINIMUM   0x32
#define BEATSTEP_GATE_MAXIMUM   0x63

// notes on configuring the BeatStep's pads and encoders by SysEx (for a possible 'second sequencer' mode)
// are in docs/beatstep-sysex-notes.md

#ifdef ENABLE_BEATSTEP_SYSEX
    // a BeatStep setting as a modulatable Parameter. its value is the base value: modulation is added on top, and
    // whenever the result changes it goes to the BeatStep through the behaviour's send_*() function.
    // value_labels, if given, names the values from the minimum up.
    class BeatstepParameter : public LDataParameter<int8_t> {
        public:
            const char *const *value_labels = nullptr;

            BeatstepParameter(
                const char *label,
                setter_func_def setter_func,
                int8_t minimum,
                int8_t maximum,
                const char *const *value_labels = nullptr
            ) : LDataParameter<int8_t>(
                    label,
                    setter_func,
                    [=]() -> int8_t { return minimum; },
                    minimum,
                    maximum
                ) {
                this->value_labels = value_labels;
            }

            bool is_in_range(int value) {
                return value >= this->minimumDataLimit
                    && value <= this->maximumDataLimit;
            }

            // set from a menu control, the console or a saved scene: becomes the base value, and base + modulation
            // is sent. values outside the range are ignored, as the BeatStep would ignore them.
            void set_base(int8_t value) {
                if (!this->is_in_range(value)) return;

                if (value == this->getCurrentDataValue()) {
                    // same base: send it anyway, as the old setters did (the BeatStep may have something else)
                    this->setTargetValueFromNormal(this->getCurrentNormalValue() + this->modulateNormalValue, true);
                    return;
                }
                this->updateValueFromData(value);
            }

            // the BeatStep reported this value (its panel, a memory recall...): it becomes the base value, without
            // being sent back. if there's modulation, base + modulation is sent at the next parameter update.
            void set_base_from_device(int8_t value) {
                if (!this->is_in_range(value)) return;

                this->setInitialValueFromData(value);
            }

            #if !defined(USE_ARX_TYPE_TRAITS)
                using LDataParameter<int8_t>::parseFormattedDataType;
                virtual const char *parseFormattedDataType(int value) override {
                    if (this->value_labels == nullptr)
                        return LDataParameter<int8_t>::parseFormattedDataType(value);
                    if (!this->is_in_range(value))
                        return "?";

                    return this->value_labels[value - this->minimumDataLimit];
                }
            #endif
    };
#endif

class DeviceBehaviour_Beatstep : virtual public DeviceBehaviourUSBBase, virtual public DividedClockedBehaviour {
    using DividedClockedBehaviour::on_restart;
    
    public:
        #define BEATSTEP_NUM_PATTERNS 16
        bool auto_advance_pattern = false;   // todo: make configurable!
        #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
            // hold length, step size and direction changes until the phrase ends: on stock or older firmware
            // they restart the pattern straight away. (from patch v10 the BeatStep times length and step size
            // changes itself, so then this only holds back direction changes.)
            bool wait_before_changing = true;
        #endif

        int8_t last_note = -1, current_note = -1;

        uint16_t vid = 0x1c75, pid = 0x0206;
        virtual uint32_t get_packed_id () override { return (this->vid<<16 | this->pid); }

        virtual const char *get_label() override {
            return "BeatStep";
        }
        virtual bool receives_midi_notes() { return true; }

        //FLASHMEM 
        virtual void setup_callbacks() override {
            if (!DeviceBehaviourUSBBase::is_connected()) return;

            this->device->setHandleNoteOn(beatstep_handle_note_on);
            this->device->setHandleNoteOff(beatstep_handle_note_off);
            this->device->setHandleSysEx(beatstep_handle_sysex);
            this->device->setHandleControlChange(beatstep_handle_control_change);
        }

        // called by connect_device() on every USB (re)connection
        virtual void init() override {
            DeviceBehaviourUSBBase::init();
            #ifdef ENABLE_BEATSTEP_SYSEX
                this->patch_seen = false;   // this may be a different BeatStep
                this->link_reset();
            #endif
        }

        // channel-16 traffic from patched firmware is state, not performance data.
        // other CCs keep the previous behaviour (ignored) unless forward_other_ccs is set.
        bool forward_other_ccs = false;
        virtual void receive_control_change(uint8_t inChannel, uint8_t inNumber, uint8_t inValue) override {
            #ifdef ENABLE_BEATSTEP_SYSEX
                if (inChannel==BEATSTEP_CTRL_CHANNEL && this->handle_ctrl_cc(inNumber, inValue))
                    return;
            #endif
            if (forward_other_ccs)
                DeviceBehaviourUSBBase::receive_control_change(inChannel, inNumber, inValue);
        }

        virtual void receive_note_on(uint8_t channel, uint8_t note, uint8_t velocity) override {
            //Serial_printf("beatstep %s got note on %i on channel %i\n", get_label(), note, channel); Serial_flush();

            this->current_note = note;
            ClockedBehaviour::receive_note_on(channel, note, 127);
        }

        virtual void receive_note_off(uint8_t channel, uint8_t note, uint8_t velocity) override {
            //Serial_printf("beatstep %s got note off %i on channel %i\n", get_label(), note, channel); Serial_flush();

            // update current / remember last played note
            this->last_note = note;
            if (this->current_note==note) 
                current_note = -1;
            ClockedBehaviour::receive_note_off(channel, note, 127);
        }

        bool already_initialised = false;
        //FLASHMEM
        virtual ParameterList *initialise_parameters() override {
            //static bool already_initialised = false;
            if (already_initialised && this->parameters!=nullptr)
                return this->parameters;
            DeviceBehaviourUSBBase::initialise_parameters();
            //Serial.println(F("\tcalling ClockedBehaviour::initialise_parameters()"));
            ClockedBehaviour::initialise_parameters();

            #ifdef ENABLE_BEATSTEP_SYSEX
                this->add_pattern_parameters();
            #endif

            already_initialised = true;

            return parameters;
        }

        #ifdef ENABLE_BEATSTEP_SYSEX
            // thank you to https://www.untergeek.de/2014/11/taming-arturias-beatstep-sysex-codes-for-programming-via-ipad/ for this info
            // stuff for advancing pattern
            void set_auto_advance_pattern(bool auto_advance_pattern) {
                this->auto_advance_pattern = auto_advance_pattern;
            }
            bool is_auto_advance_pattern() {
                return this->auto_advance_pattern;
            }

            virtual void on_end_phrase_pre_clock(uint32_t phrase) override {
                if (this->device==nullptr) return;

                if (this->auto_advance_pattern) {
                    int phrase_number = (phrase % BEATSTEP_NUM_PATTERNS);
                    this->send_preset_change(phrase_number);
                    //this->on_restart(); 
                    this->set_restart_on_bar(true);
                }

                DividedClockedBehaviour::on_end_phrase_pre_clock(phrase);
            }

            #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                // runs at the start of each phrase, before that tick's clock is sent. patched firmware (v5 and later)
                // applies a length or step size change on the next clock it gets, so sending queued changes here makes
                // step 1 land on the phrase's first clock. (they used to go out a tick earlier, in
                // on_end_phrase_pre_clock(), before the last clock of the old phrase, so they landed a clock early.)
                virtual void on_phrase(uint32_t phrase) override {
                    DividedClockedBehaviour::on_phrase(phrase);
                    if (this->device==nullptr) return;

                    if (this->wait_before_changing) {
                        // do queued changes
                        if (this->pattern_length_queued) {
                            this->set_sysex_parameter(BEATSTEP_GLOBAL, BEATSTEP_PATTERN_LENGTH, pattern_length);
                            this->pattern_length_queued = false;
                        }
                        if (this->step_size_queued) {
                            this->set_sysex_parameter(BEATSTEP_GLOBAL, BEATSTEP_STEP_SIZE, pattern_step_size);
                            this->step_size_queued = false;
                        }
                        if (this->direction_queued) {
                            this->set_sysex_parameter(BEATSTEP_GLOBAL, BEATSTEP_DIRECTION, direction);
                            this->direction_queued = false;
                        }
                    }
                }

                bool pattern_length_queued = false;
                bool step_size_queued = false;
                bool direction_queued = false;

                // patch v10 times length and step size changes itself (change mode and timing), so there's no need
                // to hold them back until the end of the phrase here
                bool should_hold_pattern_changes() {
                    return this->wait_before_changing && !this->supports_phase_lock();
                }
            #endif

            // recall one of the BeatStep's 16 memories; pattern_number counts from 0, so 0 is memory 1
            void send_preset_change(int pattern_number) {
                if (this->device==nullptr) return;

                pattern_number %= BEATSTEP_NUM_PATTERNS;
                Serial_printf(F("beatstep#send_preset_change(%i)\n"), pattern_number);

                if (this->is_patched_firmware()) {
                    // PC n on channel 16 recalls memory n+1 (1-16); the device then reports the new state itself
                    this->device->sendProgramChange(pattern_number, BEATSTEP_CTRL_CHANNEL);
                    return;
                }

                #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                    // the firmware numbers its memories 1-16; memory 0 is a special (global) slot
                    uint8_t data[] = {
                        0xF0, 0x00, 0x20, 0x6B, 0x7F, 0x42, 0x05, (uint8_t)(1 + pattern_number), 0xF7
                    };
                    this->device->sendSysEx(sizeof(data), data, true);
                #endif
            }

            // store the current pattern in one of the BeatStep's 16 memories; pattern_number counts from 0.
            // this writes the BeatStep's flash, which stalls it (and its USB) for tens of ms -- avoid while it's playing.
            void send_preset_save(int pattern_number) {
                if (this->device==nullptr) return;

                pattern_number %= BEATSTEP_NUM_PATTERNS;
                Serial_printf(F("beatstep#send_preset_save(%i)\n"), pattern_number);

                uint8_t data[] = {
                    0xF0, 0x00, 0x20, 0x6B, 0x7F, 0x42, 0x06, (uint8_t)(1 + pattern_number), 0xF7
                };
                this->device->sendSysEx(sizeof(data), data, true);
            }

            // pattern length settings
            int8_t pattern_length = 16;
            void setPatternLength(int8_t length) {
                if (this->length_parameter != nullptr) {
                    this->length_parameter->set_base(length);
                    return;
                }
                this->send_pattern_length(length);
            }
            void send_pattern_length(int8_t length) {
                length = constrain(length,BEATSTEP_PATTERN_LENGTH_MINIMUM,BEATSTEP_PATTERN_LENGTH_MAXIMUM);
                this->pattern_length = length;
                #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                    if (this->should_hold_pattern_changes()) {
                        this->pattern_length_queued = true;
                        return;
                    }
                #endif
                this->set_sysex_parameter(BEATSTEP_GLOBAL, BEATSTEP_PATTERN_LENGTH, length);
            }
            int8_t getPatternLength() {
                return pattern_length;
            }

            //step size settings
            int8_t pattern_step_size = 0;
            void setStepSize(int8_t step_size) {
                if (this->step_size_parameter != nullptr) {
                    this->step_size_parameter->set_base(step_size);
                    return;
                }
                this->send_step_size(step_size);
            }
            void send_step_size(int8_t step_size) {
                step_size = constrain(step_size,BEATSTEP_PATTERN_STEP_SIZE_MINIMUM,BEATSTEP_PATTERN_STEP_SIZE_MAXIMUM);
                this->pattern_step_size = step_size;
                #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                    if (this->should_hold_pattern_changes()) {
                        this->step_size_queued = true;
                        return;
                    }
                #endif
                this->set_sysex_parameter(BEATSTEP_GLOBAL, BEATSTEP_STEP_SIZE, step_size);
            }
            int8_t getStepSize() {
                return pattern_step_size;
            }

            //playback direction settings
            int8_t direction = 0;
            void setDirection(int8_t direction) {
                if (this->direction_parameter != nullptr) {
                    this->direction_parameter->set_base(direction);
                    return;
                }
                this->send_direction(direction);
            }
            void send_direction(int8_t direction) {
                direction = constrain(direction,0,3);
                this->direction = direction;
                #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                    if (this->wait_before_changing) {
                        this->direction_queued = true;
                        return;
                    }
                #endif
                // never restarts the pattern, so it applies straight away
                this->set_sysex_parameter(BEATSTEP_GLOBAL, BEATSTEP_DIRECTION, direction);
            }
            int8_t getDirection() {
                return this->direction;
            }

            // note swing setting (50-75%). 0 means the BeatStep hasn't told us yet.
            int8_t swing = 0;
            void setSwing(int8_t swing) {
                if (this->swing_parameter != nullptr) {
                    this->swing_parameter->set_base(swing);
                    return;
                }
                this->send_swing(swing);
            }
            void send_swing(int8_t swing) {
                // the firmware ignores a value outside its range, so don't send or keep one
                // (a project saved before the BeatStep reported has 0 here)
                if (swing < BEATSTEP_SWING_MINIMUM || swing > BEATSTEP_SWING_MAXIMUM) return;

                this->set_sysex_parameter(BEATSTEP_GLOBAL, BEATSTEP_SWING, swing);
                this->swing = swing;
            }
            int8_t getSwing() {
                return swing;
            }

            // note gate length setting (50-99%). 0 means the BeatStep hasn't told us yet.
            int8_t gate = 0;
            void setGate(int8_t gate) {
                if (this->gate_parameter != nullptr) {
                    this->gate_parameter->set_base(gate);
                    return;
                }
                this->send_gate(gate);
            }
            void send_gate(int8_t gate) {
                if (gate < BEATSTEP_GATE_MINIMUM || gate > BEATSTEP_GATE_MAXIMUM) return;

                this->set_sysex_parameter(BEATSTEP_GLOBAL, BEATSTEP_GATE, gate);
                this->gate = gate;
            }
            int8_t getGate() {
                return gate;
            }

            // note legato settings
            int8_t legato = 0;
            void setLegato(int8_t legato) {
                legato = constrain(legato, 0, 2);
                this->set_sysex_parameter(BEATSTEP_GLOBAL, BEATSTEP_LEGATO, legato);
                this->legato = legato;
            }
            int8_t getLegato() {
                return legato;
            }

            // ---- modulatable Parameters (made by initialise_parameters()) ----
            // the menu controls, console and saved scenes set their base values through the set*() functions
            // above. the Parameters send base + modulation through the send_*() functions. a value the BeatStep
            // reports (from its panel, a memory recall...) becomes the new base value.
            BeatstepParameter *rotation_parameter = nullptr;
            BeatstepParameter *window_start_parameter = nullptr;
            BeatstepParameter *length_parameter = nullptr;
            BeatstepParameter *step_size_parameter = nullptr;
            BeatstepParameter *direction_parameter = nullptr;
            BeatstepParameter *swing_parameter = nullptr;
            BeatstepParameter *gate_parameter = nullptr;

            BeatstepParameter *add_parameter(BeatstepParameter *parameter, int8_t initial_value) {
                if (!parameter->is_in_range(initial_value))
                    initial_value = parameter->minimumDataLimit;
                parameter->set_base_from_device(initial_value);
                this->parameters->add(parameter);
                return parameter;
            }

            void add_pattern_parameters() {
                static const char *const step_size_labels[] = { "1/4", "1/8", "1/16", "1/32" };
                static const char *const direction_labels[] = { "Fwd", "Rev", "Alt", "Rnd" };

                // patch v9: neither restarts the pattern
                this->rotation_parameter = this->add_parameter(
                    new BeatstepParameter(
                        "Rotation",
                        [=](int8_t steps) -> void { this->send_rotation(steps); },
                        0,
                        BEATSTEP_NUM_STEPS - 1
                    ),
                    this->get_rotation()
                );
                this->window_start_parameter = this->add_parameter(
                    new BeatstepParameter(
                        "Window start",
                        [=](int8_t step_number) -> void { this->send_window_start(step_number - 1); },
                        1,
                        BEATSTEP_NUM_STEPS
                    ),
                    this->get_window_start() + 1
                );
                // patch v10 keeps these in phase (change mode and timing); older firmware restarts the pattern
                this->length_parameter = this->add_parameter(
                    new BeatstepParameter(
                        "Length",
                        [=](int8_t length) -> void { this->send_pattern_length(length); },
                        BEATSTEP_PATTERN_LENGTH_MINIMUM,
                        BEATSTEP_PATTERN_LENGTH_MAXIMUM
                    ),
                    this->pattern_length
                );
                this->step_size_parameter = this->add_parameter(
                    new BeatstepParameter(
                        "Step size",
                        [=](int8_t step_size) -> void { this->send_step_size(step_size); },
                        BEATSTEP_PATTERN_STEP_SIZE_MINIMUM,
                        BEATSTEP_PATTERN_STEP_SIZE_MAXIMUM,
                        step_size_labels
                    ),
                    this->pattern_step_size
                );
                this->direction_parameter = this->add_parameter(
                    new BeatstepParameter(
                        "Direction",
                        [=](int8_t direction) -> void { this->send_direction(direction); },
                        0,
                        3,
                        direction_labels
                    ),
                    this->direction
                );
                this->swing_parameter = this->add_parameter(
                    new BeatstepParameter(
                        "Swing",
                        [=](int8_t swing) -> void { this->send_swing(swing); },
                        BEATSTEP_SWING_MINIMUM,
                        BEATSTEP_SWING_MAXIMUM
                    ),
                    this->swing
                );
                this->gate_parameter = this->add_parameter(
                    new BeatstepParameter(
                        "Gate",
                        [=](int8_t gate) -> void { this->send_gate(gate); },
                        BEATSTEP_GATE_MINIMUM,
                        BEATSTEP_GATE_MAXIMUM
                    ),
                    this->gate
                );
            }

            void show_reported_value(BeatstepParameter *parameter, int8_t value) {
                if (parameter == nullptr) return;

                parameter->set_base_from_device(value);
            }

            BeatstepParameter *get_parameter_for_saved_setting(unsigned int index) {
                void(DeviceBehaviour_Beatstep::*setter)(int8_t) = this->saved_settings[index].setter_func;
                if (setter == &DeviceBehaviour_Beatstep::setDirection) return this->direction_parameter;
                if (setter == &DeviceBehaviour_Beatstep::setStepSize) return this->step_size_parameter;
                if (setter == &DeviceBehaviour_Beatstep::setPatternLength) return this->length_parameter;
                if (setter == &DeviceBehaviour_Beatstep::setSwing) return this->swing_parameter;
                if (setter == &DeviceBehaviour_Beatstep::setGate) return this->gate_parameter;
                return nullptr;
            }

            #ifdef ENABLE_SCREEN
                // the Parameters' controls go on the behaviour's own page (low-memory selector), not a page of their own
                virtual bool show_dedicated_parameters_page() override {
                    return false;
                }
            #endif

            // the settings saved with a scene, under these names (old projects depend on them)
            struct saved_setting_t {
                const char *label = nullptr;
                int8_t *target_variable = nullptr;
                void(DeviceBehaviour_Beatstep::*setter_func)(int8_t) = nullptr;
            };
            #define BEATSTEP_NUM_SAVED_SETTINGS 8

            saved_setting_t saved_settings[BEATSTEP_NUM_SAVED_SETTINGS] {
                { "Direction", &this->direction,         &DeviceBehaviour_Beatstep::setDirection },
                { "Step Size", &this->pattern_step_size, &DeviceBehaviour_Beatstep::setStepSize },
                { "Steps",     &this->pattern_length,    &DeviceBehaviour_Beatstep::setPatternLength },
                { "Swing",     &this->swing,             &DeviceBehaviour_Beatstep::setSwing },
                { "Gate",      &this->gate,              &DeviceBehaviour_Beatstep::setGate },
                { "Legato",    &this->legato,            &DeviceBehaviour_Beatstep::setLegato },    // 0=off, 1=on, 2=reset
                { "Change mode", &this->change_mode,     &DeviceBehaviour_Beatstep::set_change_mode },
                { "Change on", &this->change_timing,     &DeviceBehaviour_Beatstep::set_change_timing }
            };

            bool debug_sysex = false;

            // called every main loop
            void loop(uint32_t ticks) override {
                this->link_loop();

                return DividedClockedBehaviour::loop(ticks);
            }

            // set a sequencer setting or step, addressed as in Arturia's SysEx (pp 0x50 settings, 0x52 step notes,
            // 0x53 step on/off). patched firmware gets it as a channel-16 CC. stock firmware gets nothing, unless
            // built with ENABLE_BEATSTEP_STOCK_FIRMWARE, which sends it as SysEx.
            void set_sysex_parameter(byte pp, byte cc, byte vv) {
                if (this->send_as_ctrl_cc(pp, cc, vv))
                    return;
                #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                    this->send_sysex_parameter(pp, cc, vv);
                #endif
            }

            #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                void send_sysex_parameter(byte pp, byte cc, byte vv) {
                    const uint8_t data[] = { 0xF0,0x00,0x20,0x6B,0x7F,0x42,0x02,0x00,pp,cc,vv,0xF7 };
                    if (debug_sysex) {
                        Serial_print("Sending Sysex to BeatStep\t[ ");
                        for(uint32_t i = 0 ; i < sizeof(data) ; i++) 
                            Serial_printf("%02x ", data[i]);
                        Serial_printf("] (setting %02x,%02x to %02x)\n", pp, cc, vv);
                    }
                    if (this->device)
                        this->device->sendSysEx(sizeof(data), data, true);
                }
            #endif

            // incoming sysex from the beatstep. nothing reads it now: patched firmware reports its state as
            // channel-16 CCs, and stock firmware isn't polled. shown with debug_sysex, e.g. after request_dump().
            void handle_sysex(const uint8_t *data, uint16_t length, bool complete) {
                if (!debug_sysex) return;

                Serial_print("BeatStep sent Sysex:\t[ ");
                for (uint32_t i = 0 ; i < length ; i++) {
                    Serial_printf("%02x ", data[i]);
                }
                Serial_print("] ");
                Serial_println(complete ? "complete" : "incomplete");
            }

            // ---------------------------------------------------------------- patched firmware link
            enum link_state_t : uint8_t { LINK_IDLE, LINK_PROBING, LINK_SYNCED, LINK_STOCK };
            link_state_t link_state = LINK_IDLE;
            uint8_t  patch_version = 0;
            bool     patch_seen = false;        // this BeatStep has answered a probe since it was plugged in
            uint8_t  probe_attempts = 0;
            uint8_t  heartbeat_misses = 0;
            bool     heartbeat_pending = false;
            uint32_t link_next_ms = 0;
            bool     debug_link = false;

            // mirror of the device's sequencer state; -1 = not yet known
            int8_t seq_param[BEATSTEP_NUM_SEQ_PARAMS];
            int8_t step_note[BEATSTEP_NUM_STEPS];
            int8_t step_on[BEATSTEP_NUM_STEPS];
            uint32_t state_changes = 0;         // bumped on every reported change (cheap 'dirty' counter for UI)

            // reported by patch v6 and later; -1 = not reported
            int8_t playhead = -1;               // 0-15: where the BeatStep is in the pattern, in time. kept while stopped
            int8_t loaded_memory = -1;          // 1-16: the memory last recalled or stored
            int8_t transport_playing = -1;      // 1 playing, 0 stopped
            int8_t sync_external = -1;          // 1 external clock, 0 the BeatStep's own
            // reported by patch v8 and later; -1 = not reported
            int8_t sounding_step = -1;          // 0-15: the step that sounds, after direction is applied
            // reported by patch v9 and later; -1 = not reported
            int8_t rotation = -1;               // 0..length-1: how far the pattern is rotated right from home
            int8_t window_start = -1;           // 0-15: playback runs from here for the pattern length, wrapping past 16
            // patch v10: how and when step size / length changes apply. these are what we want; the BeatStep forgets
            // them at power-off, so they're sent after every handshake. a change on its panel is reported and kept here.
            int8_t change_mode = BEATSTEP_CHANGE_MODE_PHASE_LOCK;
            int8_t change_timing = BEATSTEP_CHANGE_TIMING_STEP;
            bool change_pending = false;        // reported: a step size / length change is waiting to apply

            bool is_playing() { return this->transport_playing > 0; }

            // where the BeatStep is in the pattern, counted in steps of time from the start; -1 when stopped or not known
            int8_t get_playhead() {
                if (!this->is_playing()) return -1;

                return this->playhead;
            }
            // the step that is sounding, or -1 when stopped or not known.
            // patch v8 and later report it (CC 69), in every direction.
            // before v8 only forward playback is known: in the other directions the firmware plays a
            // different step from the one it counts (reverse, alternating and random; see
            // docs/BEATSTEP_PATCHED_FIRMWARE.md).
            int8_t get_playing_step() {
                if (!this->is_playing()) return -1;

                if (this->patch_version >= BEATSTEP_PATCH_VERSION_SOUNDING)
                    return this->sounding_step;

                #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                    // v6/v7 only report the playhead, which is the sounding step when playing forwards
                    if (this->seq_param[BEATSTEP_DIRECTION] == 0)
                        return this->get_playhead();
                #endif
                return -1;
            }

            // move the playhead to a step, 0-15 (the BeatStep wraps it to the pattern length). needs patch v6.
            // with external clock it lands on the next clock; the BeatStep ignores it while stopped.
            bool set_playhead(uint8_t step) {
                if (!this->is_patched_firmware() || this->patch_version < BEATSTEP_PATCH_VERSION_PLAYHEAD) return false;
                if (step >= BEATSTEP_NUM_STEPS) return false;

                this->send_ctrl_cc(BEATSTEP_CC_PLAYHEAD, step);
                return true;
            }

            bool supports_phase_lock() {
                return this->is_patched_firmware()
                    && this->patch_version >= BEATSTEP_PATCH_VERSION_PHASE_LOCK;
            }

            void set_change_mode(int8_t mode) {
                if (mode < 0 || mode > BEATSTEP_CHANGE_MODE_MAXIMUM) return;

                this->change_mode = mode;
                if (this->supports_phase_lock())
                    this->send_ctrl_cc(BEATSTEP_CC_CHANGE_MODE, mode);
            }
            int8_t get_change_mode() {
                return this->change_mode;
            }

            void set_change_timing(int8_t timing) {
                if (timing < 0 || timing > BEATSTEP_CHANGE_TIMING_MAXIMUM) return;

                this->change_timing = timing;
                if (this->supports_phase_lock())
                    this->send_ctrl_cc(BEATSTEP_CC_CHANGE_TIMING, timing);
            }
            int8_t get_change_timing() {
                return this->change_timing;
            }

            // tell the BeatStep that the next clock is the first beat of a bar (and of its 4- and 8-bar phrases).
            // in phase lock it also lines the pattern up on that clock. needs patch v10.
            // not sent automatically: the BeatStep only plays after a MIDI Start, and the first clock after a Start
            // is its phrase zero already. this is for the console, to check or force it by hand.
            bool send_bar_sync() {
                if (!this->supports_phase_lock()) return false;

                this->send_ctrl_cc(BEATSTEP_CC_BAR_SYNC, 0);
                return true;
            }

            bool supports_rotate() {
                return this->is_patched_firmware()
                    && this->patch_version >= BEATSTEP_PATCH_VERSION_ROTATE;
            }

            // the pattern length as the BeatStep last reported it, or 16 if not reported yet
            int8_t get_reported_length() {
                const int8_t length = this->seq_param[BEATSTEP_PATTERN_LENGTH];
                if (length < BEATSTEP_PATTERN_LENGTH_MINIMUM || length > BEATSTEP_PATTERN_LENGTH_MAXIMUM)
                    return BEATSTEP_NUM_STEPS;

                return length;
            }

            // rotation and window start; 0 until the BeatStep reports them (or without patch v9)
            int8_t get_rotation() {
                if (this->rotation < 0) return 0;

                return this->rotation;
            }
            int8_t get_window_start() {
                if (this->window_start < 0) return 0;

                return this->window_start;
            }

            // rotate the pattern so it sits 'steps' to the right of home (0 = home). the BeatStep wraps it to the
            // pattern length. it moves the stored steps inside the window; the playback position doesn't move.
            // the changed steps are reported back. needs patch v9.
            bool set_rotation(uint8_t steps) {
                steps %= BEATSTEP_NUM_STEPS;
                if (this->rotation_parameter != nullptr)
                    this->rotation_parameter->set_base(steps);
                else
                    this->send_rotation(steps);
                return this->supports_rotate();
            }
            bool send_rotation(uint8_t steps) {
                if (!this->supports_rotate()) return false;

                steps &= 0x7F;
                this->send_ctrl_cc(BEATSTEP_CC_ROTATION, steps);
                // the BeatStep doesn't echo a value the host set
                this->rotation = steps % this->get_reported_length();
                this->state_changes++;
                return true;
            }

            // rotate by 'steps' from where it is now: positive = right, negative = left. needs patch v9.
            // the BeatStep reports the new rotation itself.
            bool rotate_by(int8_t steps) {
                if (!this->supports_rotate()) return false;
                if (steps == 0) return true;

                if (steps > BEATSTEP_ROTATE_BY_MAXIMUM)
                    steps = BEATSTEP_ROTATE_BY_MAXIMUM;
                if (steps < -BEATSTEP_ROTATE_BY_MAXIMUM)
                    steps = -BEATSTEP_ROTATE_BY_MAXIMUM;

                uint8_t value = steps;
                if (steps < 0)
                    value = 128 + steps;
                this->send_ctrl_cc(BEATSTEP_CC_ROTATE_BY, value);
                return true;
            }

            // play from step 'start' (0-15) for the pattern length, wrapping past 16. never restarts the pattern.
            // moving the window makes the current pattern home (rotation 0). needs patch v9.
            bool set_window_start(uint8_t start) {
                start %= BEATSTEP_NUM_STEPS;
                // the parameter counts steps from 1, like the menu
                if (this->window_start_parameter != nullptr)
                    this->window_start_parameter->set_base(start + 1);
                else
                    this->send_window_start(start);
                return this->supports_rotate();
            }
            bool send_window_start(uint8_t start) {
                if (!this->supports_rotate()) return false;

                start %= BEATSTEP_NUM_STEPS;
                this->send_ctrl_cc(BEATSTEP_CC_WINDOW_START, start);
                // the BeatStep doesn't echo a value the host set
                this->window_start = start;
                this->rotation = 0;
                this->state_changes++;
                return true;
            }

            // true if 'step' (0-15) is inside the window that plays
            bool is_step_in_window(uint8_t step) {
                const uint8_t offset = (step + BEATSTEP_NUM_STEPS - this->get_window_start()) % BEATSTEP_NUM_STEPS;
                return offset < this->get_reported_length();
            }

            bool is_patched_firmware() { return this->link_state==LINK_SYNCED; }
            // includes the patch version the BeatStep answered with, so you can tell which build is flashed
            char link_status_text[24] = "";
            const char *get_link_status() {
                switch (this->link_state) {
                    case LINK_PROBING:
                        return "Probing...";
                    case LINK_SYNCED:
                        snprintf(link_status_text, sizeof(link_status_text), "Patched v%u, synced", this->patch_version);
                        return link_status_text;
                    case LINK_STOCK:
                        #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                            // settings and memory recall are still sent (as SysEx), but nothing is read back
                            return "Stock fw, no readback";
                        #else
                            // clock and notes only: settings need the patched firmware
                            return "Stock fw: clock only";
                        #endif
                    default:
                        return "Not connected";
                }
            }

            // forget everything and start a fresh handshake; called on every USB connect
            void link_reset() {
                memset(seq_param, -1, sizeof(seq_param));
                memset(step_note, -1, sizeof(step_note));
                memset(step_on,   -1, sizeof(step_on));
                this->playhead = -1;
                this->loaded_memory = -1;
                this->transport_playing = -1;
                this->sync_external = -1;
                this->sounding_step = -1;
                this->rotation = -1;
                this->window_start = -1;
                this->change_pending = false;
                this->link_state = LINK_PROBING;
                this->probe_attempts = 0;
                this->heartbeat_misses = 0;
                this->heartbeat_pending = false;
                this->link_next_ms = millis() + BEATSTEP_PROBE_DELAY_MS;
            }

            void send_ctrl_cc(uint8_t number, uint8_t value) {
                if (this->device) this->device->sendControlChange(number, value, BEATSTEP_CTRL_CHANNEL);
            }

            // drive the handshake and heartbeat; called from loop()
            void link_loop() {
                if (!this->device) { this->link_state = LINK_IDLE; return; }
                const uint32_t now = millis();
                if ((int32_t)(now - this->link_next_ms) < 0) return;

                switch (this->link_state) {
                    case LINK_IDLE:
                        this->link_reset();
                        break;
                    case LINK_PROBING:
                        if (this->probe_attempts < BEATSTEP_PROBE_ATTEMPTS) {
                            this->probe_attempts++;
                            this->send_ctrl_cc(BEATSTEP_CC_VERSION, 0);
                            this->link_next_ms = now + BEATSTEP_PROBE_INTERVAL_MS;
                            break;
                        }
                        if (this->patch_seen) {
                            // it has answered before, so it is patched: keep asking, slowly, rather than
                            // deciding it is stock and ignoring the reports it is still sending
                            this->send_ctrl_cc(BEATSTEP_CC_VERSION, 0);
                            this->link_next_ms = now + BEATSTEP_REPROBE_INTERVAL_MS;
                            break;
                        }
                        if (debug_link) Serial_println(F("beatstep: no answer to CC117, assuming stock firmware"));
                        this->link_state = LINK_STOCK;
                        break;
                    case LINK_SYNCED:
                        if (this->heartbeat_pending) {
                            // the reply didn't arrive in time
                            this->heartbeat_pending = false;
                            if (++this->heartbeat_misses >= BEATSTEP_HEARTBEAT_MISSES) {
                                if (debug_link) Serial_println(F("beatstep: heartbeat lost, re-handshaking"));
                                this->link_reset();
                                break;
                            }
                            this->link_next_ms = now + BEATSTEP_HEARTBEAT_MS - BEATSTEP_HEARTBEAT_TIMEOUT;
                        } else {
                            this->send_ctrl_cc(BEATSTEP_CC_VERSION, 0);
                            this->heartbeat_pending = true;
                            this->link_next_ms = now + BEATSTEP_HEARTBEAT_TIMEOUT;
                        }
                        break;
                    case LINK_STOCK:
                        break;
                }
            }

            // returns true if the CC was patched-firmware traffic and has been consumed
            bool handle_ctrl_cc(uint8_t number, uint8_t value) {
                if (number==BEATSTEP_CC_VERSION) {
                    this->patch_version = value;
                    this->patch_seen = true;
                    if (this->link_state!=LINK_SYNCED) {
                        // first contact (or re-contact): ask for the full state, then deltas
                        if (debug_link) Serial_printf("beatstep: patched firmware v%i, enabling notifications\n", value);
                        this->link_state = LINK_SYNCED;
                        this->send_ctrl_cc(BEATSTEP_CC_NOTIFY, 127);
                        if (this->supports_phase_lock()) {
                            // it forgets these at power-off
                            this->send_ctrl_cc(BEATSTEP_CC_CHANGE_MODE, this->change_mode);
                            this->send_ctrl_cc(BEATSTEP_CC_CHANGE_TIMING, this->change_timing);
                        }
                        this->link_next_ms = millis() + BEATSTEP_HEARTBEAT_MS;
                    }
                    this->heartbeat_pending = false;
                    this->heartbeat_misses = 0;
                    return true;
                }
                // only treat other channel-16 CCs as state once we know the firmware is patched,
                // so stock-firmware users with controls mapped to channel 16 are unaffected
                if (this->link_state!=LINK_SYNCED)
                    return false;

                if (number>=BEATSTEP_CC_STEP_NOTE && number<BEATSTEP_CC_STEP_NOTE+BEATSTEP_NUM_STEPS) {
                    this->step_note[number-BEATSTEP_CC_STEP_NOTE] = value;
                } else if (number>=BEATSTEP_CC_STEP_ON && number<BEATSTEP_CC_STEP_ON+BEATSTEP_NUM_STEPS) {
                    this->step_on[number-BEATSTEP_CC_STEP_ON] = value ? 1 : 0;
                } else if (number>=BEATSTEP_CC_SEQ_PARAM && number<BEATSTEP_CC_SEQ_PARAM+BEATSTEP_NUM_SEQ_PARAMS) {
                    this->apply_reported_seq_param(number-BEATSTEP_CC_SEQ_PARAM, value);
                } else if (number==BEATSTEP_CC_PLAYHEAD) {
                    // only sent while playing, and only when it changes, so the last value is kept while stopped
                    this->playhead = value;
                } else if (number==BEATSTEP_CC_MEMORY) {
                    this->loaded_memory = value;
                } else if (number==BEATSTEP_CC_TRANSPORT) {
                    this->transport_playing = value ? 1 : 0;
                } else if (number==BEATSTEP_CC_SYNC) {
                    this->sync_external = value ? 1 : 0;
                } else if (number==BEATSTEP_CC_SOUNDING) {
                    // sent after every playhead report while playing, so it's kept while stopped too
                    this->sounding_step = value;
                } else if (number==BEATSTEP_CC_ROTATION) {
                    // resets to 0 on memory recall, length change and window move
                    this->rotation = value;
                    this->show_reported_value(this->rotation_parameter, value);
                } else if (number==BEATSTEP_CC_WINDOW_START) {
                    this->window_start = value;
                    this->show_reported_value(this->window_start_parameter, value + 1);
                } else if (number==BEATSTEP_CC_CHANGE_MODE) {
                    // changed on the BeatStep's panel: keep it, so it's sent again after a reconnect
                    if (value <= BEATSTEP_CHANGE_MODE_MAXIMUM)
                        this->change_mode = value;
                } else if (number==BEATSTEP_CC_CHANGE_TIMING) {
                    if (value <= BEATSTEP_CHANGE_TIMING_MAXIMUM)
                        this->change_timing = value;
                } else if (number==BEATSTEP_CC_CHANGE_PENDING) {
                    this->change_pending = value >= 64;
                } else {
                    return false;
                }
                this->state_changes++;
                return true;
            }

            // a sequencer parameter changed on the device: update the mirror and the existing
            // member variables, so menus and saved scenes show what the BeatStep is actually doing.
            // the BeatStep's value wins over a change that was still waiting for the phrase end.
            void apply_reported_seq_param(uint8_t p, int8_t value) {
                this->seq_param[p] = value;
                switch (p) {
                    case BEATSTEP_DIRECTION:
                        this->direction = value;
                        #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                            this->direction_queued = false;
                        #endif
                        this->show_reported_value(this->direction_parameter, value);
                        break;
                    case BEATSTEP_STEP_SIZE:
                        this->pattern_step_size = value;
                        #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                            this->step_size_queued = false;
                        #endif
                        this->show_reported_value(this->step_size_parameter, value);
                        break;
                    case BEATSTEP_PATTERN_LENGTH:
                        this->pattern_length = value;
                        #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                            this->pattern_length_queued = false;
                        #endif
                        this->show_reported_value(this->length_parameter, value);
                        break;
                    case BEATSTEP_SWING:
                        this->swing = value;
                        this->show_reported_value(this->swing_parameter, value);
                        break;
                    case BEATSTEP_GATE:
                        this->gate = value;
                        this->show_reported_value(this->gate_parameter, value);
                        break;
                    case BEATSTEP_LEGATO:
                        this->legato = value;
                        break;
                }
            }

            // route a SysEx-style set through channel 16 when possible; returns true if sent
            bool send_as_ctrl_cc(byte pp, byte cc, byte vv) {
                if (!this->is_patched_firmware()) return false;
                if (pp==BEATSTEP_GLOBAL && cc<BEATSTEP_NUM_SEQ_PARAMS && cc!=1) {
                    this->send_ctrl_cc(BEATSTEP_CC_SEQ_PARAM + cc, vv);
                    this->seq_param[cc] = vv;
                    return true;
                }
                if (pp==0x52 && cc<BEATSTEP_NUM_STEPS) { this->set_step_note(cc, vv); return true; }
                if (pp==0x53 && cc<BEATSTEP_NUM_STEPS) { this->set_step_on(cc, vv!=0); return true; }
                return false;
            }

            // direct step editing. stock firmware only gets it with ENABLE_BEATSTEP_STOCK_FIRMWARE (as SysEx).
            void set_step_note(uint8_t step, uint8_t note) {
                if (step>=BEATSTEP_NUM_STEPS) return;
                note &= 0x7F;
                this->step_note[step] = note;
                if (this->is_patched_firmware()) {
                    this->send_ctrl_cc(BEATSTEP_CC_STEP_NOTE + step, note);
                    return;
                }
                #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                    this->send_sysex_parameter(0x52, step, note);
                #endif
            }
            void set_step_on(uint8_t step, bool on) {
                if (step>=BEATSTEP_NUM_STEPS) return;
                uint8_t value = 0;
                if (on)
                    value = 127;
                this->step_on[step] = on;
                if (this->is_patched_firmware()) {
                    this->send_ctrl_cc(BEATSTEP_CC_STEP_ON + step, value);
                    return;
                }
                #ifdef ENABLE_BEATSTEP_STOCK_FIRMWARE
                    this->send_sysex_parameter(0x53, step, value);
                #endif
            }
            int8_t get_step_note(uint8_t step) { return step<BEATSTEP_NUM_STEPS ? this->step_note[step] : -1; }
            int8_t get_step_on(uint8_t step)   { return step<BEATSTEP_NUM_STEPS ? this->step_on[step]   : -1; }

            // ask for the three-message SysEx dump (patched firmware only); arrives via handle_sysex()
            void request_dump() {
                if (this->is_patched_firmware()) this->send_ctrl_cc(BEATSTEP_CC_DUMP, 0);
            }

            // serial console: 'beatstep' shows what the firmware has reported, 'beatstep resync' redoes the handshake,
            // 'beatstep jump <step>' moves the playhead, 'beatstep rotate <n>' and 'beatstep window <step>' rotate and
            // window the pattern. called from debug_console.h; the code is in behaviour_beatstep.cpp
            void print_console_help();
            bool execute_console_command(const char *subcommand, const char *arguments);
            void print_rotate_not_sent();

            virtual void setup_saveable_settings() override {
                DeviceBehaviourUltimateBase::setup_saveable_settings();
                DividedClockedBehaviour::setup_saveable_settings();

                for (unsigned int i = 0 ; i < BEATSTEP_NUM_SAVED_SETTINGS ; i++) {
                    // settings that are also Parameters save the base value (what the Parameter saves too), not
                    // the value with modulation added, so loading either one gives the same result
                    int8_t *variable = saved_settings[i].target_variable;
                    BeatstepParameter *parameter = this->get_parameter_for_saved_setting(i);
                    if (parameter != nullptr)
                        variable = &parameter->currentDataValue;

                    register_setting(new LSaveableSetting<int8_t>(
                        saved_settings[i].label,
                        "Sysex",
                        variable,
                        [=](int8_t v) {
                            (this->*(saved_settings[i].setter_func))(v);
                        }
                    ), SL_SCOPE_SCENE | SL_SCOPE_CLIP);
                }
            }
        #endif

        #ifdef ENABLE_SCREEN
            FLASHMEM
            virtual MenuItemList *make_menu_items() override;
            virtual MenuItemList *make_menu_items_device() override;
        #endif

};
extern DeviceBehaviour_Beatstep *behaviour_beatstep;

#ifdef ENABLE_BEATSTEP_2
    class DeviceBehaviour_Beatstep_2 : virtual public DeviceBehaviour_Beatstep {
        public:

        virtual const char *get_label() override {
            return "BeatStep#2";
        }

        //FLASHMEM 
        virtual void setup_callbacks() override {
            if (!DeviceBehaviourUSBBase::is_connected()) return;

            this->device->setHandleNoteOn(beatstep_2_handle_note_on);
            this->device->setHandleNoteOff(beatstep_2_handle_note_off);
            this->device->setHandleSysEx(beatstep_2_handle_sysex);
            this->device->setHandleControlChange(beatstep_2_handle_control_change);
        }
    };
    extern DeviceBehaviour_Beatstep_2 *behaviour_beatstep_2;
#endif

#endif

#endif