// behaviour for APC40 MKII

#pragma once

#include <Arduino.h>
#include "Config.h"

#ifdef ENABLE_APC40MKII

#ifndef APC40_INPUT_FEATURES_CONFIGURED_EXTERNALLY
    #define ENABLE_APC40_DEVICE_KNOBS
    // Enable these per app need; each group is independent.
    // #define ENABLE_APC40_CLIP_PADS
    // #define ENABLE_APC40_TRACK_BUTTONS
    // #define ENABLE_APC40_GENERAL_BUTTONS
#endif

#ifndef DISABLE_APC40_PROBE
    #define ENABLE_APC40_PROBE      // `apc ...` serial console commands for checking real LED/ring behaviour
#endif

#ifdef ENABLE_APC40_EUCLIDEAN_DEVICE_KNOBS
    #ifndef ENABLE_SESSION
        #error "ENABLE_APC40_EUCLIDEAN_DEVICE_KNOBS requires ENABLE_SESSION (the device knobs follow the selected lane)"
    #endif
    // device knobs edit the selected lane's settings directly, so they are not also modulation sources
    #undef ENABLE_APC40_DEVICE_KNOBS
    #include "menu_direct_control_feedback.h"
#endif

#ifdef ENABLE_PARAMETERS
    #define APC40_ENABLE_PARAMETERS 1
#endif

#include "behaviours/behaviour_base_usb.h"
#include "usb/multi_usb_handlers.h"
#include "clock.h"
#include "transport_state.h"
#include <APC40Controller.h>
#include <APC40Transport.h>
#include <APC40Constants.h>
#ifdef ENABLE_PROGRESSION
    #include "arranger.h"
#endif
#ifdef ENABLE_SESSION
    #include "session/session_lanes.h"
#endif

// use parameter library adapter to handle cc events
#include "midi/midi_cc_source.h"
#include <APC40ParameterInputs.h>

void apc40mkii_note_on(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity);
void apc40mkii_note_off(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity);
void apc40mkii_control_change(uint8_t inChannel, uint8_t inNumber, uint8_t inValue);


class APC40USBHostTransport : public APC40Transport {
    private:
        MIDIDeviceBase *device = nullptr;

    public:
        void set_device(MIDIDeviceBase *connected_device);
        virtual bool open() override;
        virtual void close() override;
        virtual bool isConnected() const override;
        virtual bool sendMessage(const uint8_t *data, std::size_t size) override;
        bool receiveMidiMessage(uint8_t status, uint8_t channel, uint8_t data1, uint8_t data2);
};

class APC40TempoKnobWrapper {
    public:
    void apply_delta(int16_t delta) {
        set_bpm(get_bpm() + (float)delta);
    }
};

class DeviceBehaviour_APC40MKII : virtual public DeviceBehaviourUSBBase, virtual public MIDI_CC_Source {
    private:
        APC40USBHostTransport apc_transport;
        APC40Controller apc_controller;

        #ifdef ENABLE_PROGRESSION
            uint8_t scene_bank = 0;
            uint8_t scene_buttons_held = 0;
            int8_t scene_led_current = -2;
            int8_t scene_led_pending = -2;
            int8_t scene_led_bank = -1;

            void update_scene_launch_leds(bool force = false) {
                if (!arranger || !apc_controller.device.isConnected()) return;
                const int8_t current = arranger->current_section;
                const int8_t pending = arranger->pending_phrase_section;
                if (!force && current == scene_led_current && pending == scene_led_pending &&
                        scene_bank == scene_led_bank) return;
                for (uint8_t button = 0; button < 5; ++button) {
                    const int8_t section = scene_bank * 5 + button;
                    const uint8_t colour = section == pending ? 2 : (section == current ? 1 : 0);
                    apc_controller.feedback.setButtonLED(
                        APC40MKII::scene::SCENE_LAUNCH_ROW_1 + button, 1, colour
                    );
                }
                scene_led_current = current;
                scene_led_pending = pending;
                scene_led_bank = scene_bank;
            }

            void handle_scene_button(uint8_t channel, uint8_t note, bool pressed, bool learning) {
                if (channel != 1) return;
                int button = -1;
                if (note >= APC40MKII::scene::SCENE_LAUNCH_ROW_1 &&
                    note <= APC40MKII::scene::SCENE_LAUNCH_ROW_5)
                    button = note - APC40MKII::scene::SCENE_LAUNCH_ROW_1;
                else if (note == APC40MKII::device::NOTE_BUTTON_BANK_SELECT_UP)
                    button = 5;
                else if (note == APC40MKII::device::NOTE_BUTTON_BANK_SELECT_DOWN)
                    button = 6;
                if (button < 0) return;
                const uint8_t mask = 1u << button;
                if (!pressed) {
                    scene_buttons_held &= ~mask;
                    return;
                }
                if (scene_buttons_held & mask) return;
                scene_buttons_held |= mask;
                if (learning || arranger == nullptr) return;
                if (button == 5) {
                    if (scene_bank > 0) --scene_bank;
                } else if (button == 6) {
                    if ((scene_bank + 1) * 5 < NUM_SONG_SECTIONS) ++scene_bank;
                } else {
                    const int8_t section = scene_bank * 5 + button;
                    if (section >= NUM_SONG_SECTIONS) return;
                    if (arranger->pending_phrase_section == section)
                        arranger->cancel_phrase_section();
                    else
                        arranger->queue_phrase_section(section);
                }
                update_scene_launch_leds(true);
            }
        #endif

        #ifdef ENABLE_SESSION
            uint32_t drawn_lane_revision = 0;
            bool lane_leds_drawn = false;

            // Track Select LEDs show which lane is selected (these LEDs can only be on or off)
            void update_lane_select_leds(bool force = false) {
                if (!this->apc_controller.device.isConnected())
                    return;
                if (!force && this->lane_leds_drawn && this->drawn_lane_revision == session_lanes.revision())
                    return;
                for (uint8_t lane = 0; lane < SessionLanes::lane_count; ++lane) {
                    uint8_t state = 0;
                    if (lane == session_lanes.selected())
                        state = 1;
                    this->apc_controller.feedback.setButtonLED(APC40MKII::tracks::BUTTON_SELECTOR, lane, state);
                }
                this->drawn_lane_revision = session_lanes.revision();
                this->lane_leds_drawn = true;
            }

            // Track Select N selects lane N (incoming channels are 1-based)
            void handle_track_select(uint8_t channel, uint8_t note, bool pressed) {
                if (
                    note != APC40MKII::tracks::BUTTON_SELECTOR
                    || channel < 1
                    || channel > SessionLanes::lane_count
                    || !pressed
                )
                    return;
                session_lanes.select(channel - 1);
            }

            static constexpr uint32_t lock_led_check_interval_ms = 50;
            static constexpr uint32_t lock_led_flash_ms = 250;     // Record Arm can't blink by itself, so "lock" flashes in software
            uint32_t lock_leds_checked_at = 0;
            uint8_t drawn_lock_leds[SessionLanes::lane_count] = {};

            // Record Arm LEDs show lane locks: solid = frozen, flashing = locked (modulation on).
            // Locks can also change from menus or the APCMini, so the real state is checked regularly
            // and only changes are sent.
            void update_lane_lock_leds(bool force = false) {
                if (!this->apc_controller.device.isConnected())
                    return;
                const uint32_t now = millis();
                if (!force && (now - this->lock_leds_checked_at) < lock_led_check_interval_ms)
                    return;
                this->lock_leds_checked_at = now;
                const bool flash_phase_on = (now / lock_led_flash_ms) % 2 == 0;
                for (uint8_t lane = 0; lane < SessionLanes::lane_count; ++lane) {
                    uint8_t state = 0;
                    const LaneLock lock = session_lanes.lane_lock(lane);
                    if (lock == LaneLock::Frozen)
                        state = 1;
                    else if (lock == LaneLock::Locked && flash_phase_on)
                        state = 1;
                    if (!force && this->drawn_lock_leds[lane] == state)
                        continue;
                    this->apc_controller.feedback.setButtonLED(APC40MKII::tracks::BUTTON_RECORD, lane, state);
                    this->drawn_lock_leds[lane] = state;
                }
            }

            // Record Arm N freezes or unlocks lane N; Shift + Record Arm locks it with modulation on
            void handle_record_arm(uint8_t channel, uint8_t note, bool pressed) {
                if (
                    note != APC40MKII::tracks::BUTTON_RECORD
                    || channel < 1
                    || channel > SessionLanes::lane_count
                    || !pressed
                )
                    return;
                session_lanes.press_lane_lock(channel - 1, this->apc40mkii_shift_held);
                this->lock_leds_checked_at = 0;    // redraw on the next loop
            }
        #endif

        APC40CueKnobParameterInput *cue_knob_input = nullptr;
        APC40LogicalKnobParameterInput *track_knob_inputs[3][8] = {};
        #ifdef ENABLE_APC40_DEVICE_KNOBS
            APC40LogicalKnobParameterInput *device_knob_inputs[8][8] = {};
        #endif
        APC40TempoKnobWrapper *tempo_knob_input = nullptr;
        APC40ParameterInputMap apc_control_inputs;

        MIDICCParameterInput *track_fader_inputs[8] = {};
        MIDICCParameterInput *master_fader_input = nullptr;
        MIDICCParameterInput *crossfader_input = nullptr;

        #ifdef ENABLE_APC40_DEVICE_KNOBS
            void initialize_device_knob_inputs() {
                for (uint8_t bank = 0; bank < 8; ++bank) {
                    for (uint8_t knob = 0; knob < 8; ++knob) {
                        this->device_knob_inputs[bank][knob] = new APC40LogicalKnobParameterInput(
                            this->apc_controller, bank, knob
                        );
                        this->addParameterInput(this->device_knob_inputs[bank][knob]);
                        #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                        this->apc_control_inputs.bind(this->device_knob_inputs[bank][knob]->get_control_id(),
                            this->device_knob_inputs[bank][knob]);
                        #endif
                    }
                }
            }
        #endif

        #ifdef ENABLE_APC40_EUCLIDEAN_DEVICE_KNOBS
            DirectControlFeedback device_knob_feedback{"APC40"};

            // device bank N shows knob page N of the selected lane's behaviour (session/lane_knobs.h)
            static bool get_lane_knob(uint8_t bank, uint8_t knob, LaneKnob &out) {
                if (knob >= LaneKnobPage::knob_count)
                    return false;
                LaneKnobPage page;
                if (!session_lanes.get_knob_page(session_lanes.selected(), bank, page))
                    return false;
                out = page.knobs[knob];
                return out.valid();
            }

            static double get_control_positions(const DirectControl &control, const DirectControlHost &host) {
                const double step = control.step(host);
                if (!(step > 0.0))
                    return 0.0;
                return std::round((control.maximum(host) - control.minimum(host)) / step);
            }

            static double device_knob_to_value(const DirectControl &control, const DirectControlHost &host, uint8_t knob_value) {
                const double positions = get_control_positions(control, host);
                const double position = std::floor((knob_value * positions + 63.0) / 127.0);
                if (position >= positions)
                    return control.maximum(host);
                return control.minimum(host) + position * control.step(host);
            }

            static uint8_t value_to_device_knob(const DirectControl &control, const DirectControlHost &host, double value) {
                const double positions = get_control_positions(control, host);
                if (!(positions > 0.0))
                    return 0;
                double position = std::round((value - control.minimum(host)) / control.step(host));
                if (!(position > 0.0))
                    return 0;
                if (position > positions)
                    position = positions;
                return static_cast<uint8_t>(std::floor((position * 127.0 + std::floor(positions / 2.0)) / positions));
            }

            // The value step a knob position lands on (several knob positions can share a step).
            static long knob_step_index(const DirectControl &control, const DirectControlHost &host, uint8_t knob_value) {
                const double positions = get_control_positions(control, host);
                const double position = std::floor((knob_value * positions + 63.0) / 127.0);
                if (position >= positions)
                    return static_cast<long>(positions);
                return static_cast<long>(position);
            }

            // The step a value sits on, compared as a whole number so rounding errors don't count.
            static long value_step_index(const DirectControl &control, const DirectControlHost &host, double value) {
                const double step = control.step(host);
                if (!(step > 0.0))
                    return 0;
                const double positions = get_control_positions(control, host);
                double position = std::round((value - control.minimum(host)) / step);
                if (position < 0.0)
                    position = 0.0;
                else if (position > positions)
                    position = positions;
                return static_cast<long>(position);
            }

            void handle_device_knob(uint8_t bank, uint8_t knob, uint8_t value) {
                LaneKnob target;
                if (!get_lane_knob(bank, knob, target))
                    return;
                const double new_value = device_knob_to_value(*target.control, *target.host, value);
                if (target.control->set(*target.host, new_value))
                    this->device_knob_feedback.report_change(*target.host, *target.control);
            }

            // Rings of the visible page follow the values (whoever changed them); knobs with nothing
            // mapped go dark. A ring only moves when its position no longer maps to the value, so
            // turning isn't fought.
            void update_device_knob_rings() {
                const uint8_t bank = session_lanes.knob_page();
                LaneKnobPage page;
                const bool has_page = session_lanes.get_knob_page(session_lanes.selected(), bank, page);
                for (uint8_t knob = 0; knob < LaneKnobPage::knob_count; ++knob) {
                    const APC40ControlId id {APC40ControlKind::DeviceKnob, bank, knob};
                    APC40VirtualEncoderState state;
                    if (!this->apc_controller.getKnobState(id, state))
                        continue;

                    if (!has_page || !page.knobs[knob].valid()) {
                        if (state.ringMode == APC40EncoderRingMode::Off)
                            continue;
                        state.ringMode = APC40EncoderRingMode::Off;
                        this->apc_controller.setKnobState(id, state);
                        continue;
                    }

                    const DirectControl &control = *page.knobs[knob].control;
                    const DirectControlHost &host = *page.knobs[knob].host;
                    const double value = control.get(host);
                    const uint8_t ring = value_to_device_knob(control, host, value);
                    // centred knobs (e.g. master density) light from the middle, so "normal" is visible
                    APC40EncoderPolarity polarity = APC40EncoderPolarity::Unipolar;
                    if (page.knobs[knob].centred)
                        polarity = APC40EncoderPolarity::Bipolar;
                    // leave the ring alone while the knob's own position still lands on the value's step:
                    // pushing it to the "proper" position would fight slow turns
                    if (
                        state.ringMode == APC40EncoderRingMode::Automatic
                        && state.polarity == polarity
                        && (
                            state.value == ring
                            || knob_step_index(control, host, state.value) == value_step_index(control, host, value)
                        )
                    )
                        continue;
                    state.value = ring;
                    state.polarity = polarity;
                    state.ringMode = APC40EncoderRingMode::Automatic;
                    this->apc_controller.setKnobState(id, state);
                }
            }
        #endif

        #ifdef APC40_HAS_NOTE_INPUTS
            APC40NoteParameterInput *add_note_parameter_input(APC40ControlId control,
                    const char *name, const char *group_name) {
                auto *input = new APC40NoteParameterInput(
                    const_cast<char *>(name), group_name, control
                );
                if (!this->apc_control_inputs.bind_note(control, input)) {
                    delete input;
                    return nullptr;
                }
                this->addParameterInput(input);
                return input;
            }

            void initialize_note_parameter_inputs() {
                #ifdef ENABLE_APC40_CLIP_PADS
                for (uint8_t row = 0; row < 5; ++row) {
                    for (uint8_t track = 0; track < 8; ++track) {
                        char name[17];
                        snprintf(name, sizeof(name), "Clip %u.%u",
                            static_cast<unsigned>(row + 1), static_cast<unsigned>(track + 1));
                        const uint8_t note = static_cast<uint8_t>((4 - row) * 8 + track);
                        this->add_note_parameter_input(
                            {APC40ControlKind::Pad, 0, note}, name, "APC40 Clip Pads"
                        );
                    }
                }
                #endif

                #ifdef ENABLE_APC40_TRACK_BUTTONS
                static const uint8_t track_button_notes[] = {
                    APC40MKII::tracks::BUTTON_ASSIGN_AB,
                    APC40MKII::tracks::BUTTON_RECORD,
                    APC40MKII::tracks::BUTTON_SOLO,
                    APC40MKII::tracks::BUTTON_ACTIVATOR,
                    APC40MKII::tracks::BUTTON_SELECTOR,
                    APC40MKII::scene::BUTTON_CLIP_STOP
                };
                static const char *const track_button_names[] = {
                    "Assign", "Record", "Solo", "Activator", "Select", "Clip Stop"
                };
                constexpr uint8_t track_button_count =
                    sizeof(track_button_notes) / sizeof(track_button_notes[0]);
                for (uint8_t track = 0; track < 8; ++track) {
                    for (uint8_t button = 0; button < track_button_count; ++button) {
                        char name[17];
                        snprintf(name, sizeof(name), "T%u %s",
                            static_cast<unsigned>(track + 1), track_button_names[button]);
                        this->add_note_parameter_input(
                            {APC40ControlKind::Button, track, track_button_notes[button]},
                            name, "APC40 Track Buttons"
                        );
                    }
                }
                #endif

                #ifdef ENABLE_APC40_GENERAL_BUTTONS
                    static const uint8_t general_button_notes[] = {
                        APC40MKII::device::NOTE_BUTTON_1, APC40MKII::device::NOTE_BUTTON_2,
                        APC40MKII::device::NOTE_BUTTON_3, APC40MKII::device::NOTE_BUTTON_4,
                        APC40MKII::device::NOTE_BUTTON_5, APC40MKII::device::NOTE_BUTTON_6,
                        APC40MKII::device::NOTE_BUTTON_7, APC40MKII::device::NOTE_BUTTON_8,
                        APC40MKII::tracks::NOTE_BUTTON_PAN, APC40MKII::tracks::NOTE_BUTTON_SENDS,
                        APC40MKII::tracks::NOTE_BUTTON_USER,
                        APC40MKII::scene::BUTTON_CLIP_STOP_ALL,
                        APC40MKII::scene::SCENE_LAUNCH_ROW_1, APC40MKII::scene::SCENE_LAUNCH_ROW_2,
                        APC40MKII::scene::SCENE_LAUNCH_ROW_3, APC40MKII::scene::SCENE_LAUNCH_ROW_4,
                        APC40MKII::scene::SCENE_LAUNCH_ROW_5,
                        APC40MKII::tempo::NOTE_BUTTON_METRONOME, APC40MKII::tempo::NOTE_BUTTON_TAP_TEMPO,
                        APC40MKII::tempo::NOTE_BUTTON_NUDGE_LEFT, APC40MKII::tempo::NOTE_BUTTON_NUDGE_RIGHT,
                        APC40MKII::transport::NOTE_BUTTON_PLAY, APC40MKII::transport::NOTE_BUTTON_RECORD,
                        APC40MKII::transport::NOTE_BUTTON_SESSION, NOTE_BUTTON_SHIFT,
                        APC40MKII::device::NOTE_BUTTON_BANK_SELECT_UP,
                        APC40MKII::device::NOTE_BUTTON_BANK_SELECT_DOWN,
                        APC40MKII::device::NOTE_BUTTON_BANK_SELECT_RIGHT,
                        APC40MKII::device::NOTE_BUTTON_BANK_SELECT_LEFT,
                        APC40MKII::device::NOTE_BUTTON_BANK
                    };
                    constexpr uint8_t general_button_count =
                        sizeof(general_button_notes) / sizeof(general_button_notes[0]);
                    for (uint8_t index = 0; index < general_button_count; ++index) {
                        char name[17];
                        snprintf(name, sizeof(name), "Button %u",
                            static_cast<unsigned>(general_button_notes[index]));
                        this->add_note_parameter_input(
                            {APC40ControlKind::Button, 0, general_button_notes[index]},
                            name, "APC40 Buttons"
                        );
                    }
                #endif
            }

            void update_note_parameter_inputs(uint8_t channel, uint8_t note, APC40InputPhase phase) {
                if (channel < 1 || channel > 16)
                    return;
                const uint8_t zero_based_channel = channel - 1;
                for (APC40ControlKind kind : {APC40ControlKind::Button, APC40ControlKind::Pad}) {
                    auto *input = static_cast<APC40NoteParameterInput *>(this->apc_control_inputs.resolve(
                        {kind, zero_based_channel, note}
                    ));
                    if (input != nullptr)
                        input->apply(phase);
                }
            }
        #endif

        void synchronize_transport_state() {
            this->apc_controller.setPlayState(playing);
            this->apc_controller.setRecordState(transport_state.record_enabled);
        }


        #ifdef ENABLE_PARAMETERS_MIDI_LEARN
            uint32_t midi_learn_revision = 0;

            void synchronize_midi_learn_state() {
                const uint32_t revision = parameter_manager->get_midi_learn_revision();
                if (revision != this->midi_learn_revision) {
                    this->apc_controller.setMIDILearnDeviceState(false);
                    this->midi_learn_revision = revision;
                }
                this->apc_controller.setMIDILearnHostState(
                    parameter_manager->is_midi_learn_active()
                );
            }
        #endif
        
    public:

        uint16_t vid = 0x09e8, pid = 0x0029;
        virtual uint32_t get_packed_id () override { return (this->vid<<16 | this->pid); }

        virtual const char *get_label() override {
            return "APC40MKii";
        }
        virtual bool receives_midi_notes() { return true; }

        bool apc40mkii_shift_held = false;

        std::function<void()> on_session_pressed;

        void set_session_state(bool active) {
            this->apc_controller.setSessionState(active);
        }

        #ifdef ENABLE_APC40_PROBE
            static constexpr uint8_t midi_clock = 0xF8;
            static constexpr uint8_t midi_start = 0xFA;
            static constexpr uint8_t midi_stop = 0xFC;

            // while held, loop() leaves every LED and ring exactly as the probe commands set them
            bool probe_hold = false;
            bool probe_clock = false;

            APC40Device &get_probe_device() {
                return this->apc_controller.device;
            }

            void set_probe_clock(bool enabled) {
                if (enabled == this->probe_clock)
                    return;
                this->probe_clock = enabled;
                if (enabled)
                    this->sendRealTime(midi_start);
                else
                    this->sendRealTime(midi_stop);
                this->sendNow();
            }

            virtual void send_clock(uint32_t ticks) override {
                if (!this->probe_clock || !this->is_connected())
                    return;
                this->sendRealTime(midi_clock);
                this->sendNow();
            }
        #endif

        bool get_record_enabled() const {
            return transport_state.record_enabled;
        }

        void set_record_enabled(bool enabled) {
            transport_state.record_enabled = enabled;
            this->synchronize_transport_state();
        }

        APC40LogicalKnobParameterInput *get_track_knob_input(APC40TrackKnobBank bank, uint8_t track) const {
            const uint8_t bank_index = static_cast<uint8_t>(bank);
            return bank_index < 3 && track < 8 ? this->track_knob_inputs[bank_index][track] : nullptr;
        }

        APC40LogicalKnobParameterInput *get_device_knob_input(uint8_t bank, uint8_t knob) const {
            #ifdef ENABLE_APC40_DEVICE_KNOBS
                return bank < 8 && knob < 8 ? this->device_knob_inputs[bank][knob] : nullptr;
            #else
                (void)bank;
                (void)knob;
                return nullptr;
            #endif
        }

        APC40NoteParameterInput *get_note_input(APC40ControlId control) const {
            #ifdef APC40_HAS_NOTE_INPUTS
                if (control.kind != APC40ControlKind::Button && control.kind != APC40ControlKind::Pad)
                    return nullptr;
                return static_cast<APC40NoteParameterInput *>(this->apc_control_inputs.resolve(control));
            #else
                (void)control;
                return nullptr;
            #endif
        }

        DeviceBehaviour_APC40MKII() : DeviceBehaviourUSBBase(), apc_controller(apc_transport) {

            this->apc_controller.setup_banks();
            for (uint8_t bank = 0; bank < 3; ++bank) {
                for (uint8_t track = 0; track < 8; ++track) {
                    this->track_knob_inputs[bank][track] = new APC40LogicalKnobParameterInput(
                        this->apc_controller,
                        static_cast<APC40TrackKnobBank>(bank),
                        track
                    );
                    this->addParameterInput(this->track_knob_inputs[bank][track]);
                    #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                        this->apc_control_inputs.bind(this->track_knob_inputs[bank][track]->get_control_id(),
                            this->track_knob_inputs[bank][track]);
                    #endif
                }
            }

            #ifdef ENABLE_APC40_DEVICE_KNOBS
                this->initialize_device_knob_inputs();
            #endif
            #ifdef APC40_HAS_NOTE_INPUTS
                this->initialize_note_parameter_inputs();
            #endif

            for (uint8_t track = 0; track < 8; ++track) {
                this->track_fader_inputs[track] = this->addCCParameterInput(
                    APC40Controller::getTrackFaderName(track),
                    "APC40 Faders",
                    (byte)APC40MKII::tracks::CC_FADER,
                    (byte)(track + 1)
                );
                #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                    this->apc_control_inputs.bind({APC40ControlKind::TrackFader, 0, track},
                        this->track_fader_inputs[track]);
                #endif
            }

            // Master fader.  normal cc input, handled as a regular MIDI CC input via midi_cc_source
            this->master_fader_input = this->addCCParameterInput(
                "MasterFader", 
                "APC40 Faders", 
                (byte)APC40MKII::tracks::CC_FADER_MASTER,
                (byte)APC40MKII::tracks::CHAN_FADER_MASTER
            );
                        
            // Cue knob.  logical input, handled via the APC40MKII library
            this->cue_knob_input = new APC40CueKnobParameterInput(
                (char *)"CueKnob", 
                "APC40MKII"
            );
            this->addParameterInput(this->cue_knob_input);

            // Crossfader. regular input, handled as a normal MIDI CC input via midi_cc_source
            // todo: make this output bipolar by default..
            // think will need to implement bipolar mode for MIDICCParameterInput inputs,
            // or maybe a new class for that
            this->crossfader_input = this->addCCParameterInput(
                "Crossfader", 
                "APC40MKII", 
                (byte)APC40MKII::CC_CROSSFADER,
                (byte)APC40MKII::CHAN_CROSSFADER
            );
            #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                this->apc_control_inputs.bind({APC40ControlKind::MasterFader, 0, 0}, this->master_fader_input);
                this->apc_control_inputs.bind({APC40ControlKind::Crossfader, 0, 0}, this->crossfader_input);
                this->apc_control_inputs.bind({APC40ControlKind::CueEncoder, 0, 0}, this->cue_knob_input);
            #endif

            // Tempo knob - uses deltas, directly bound to the APC40MKII tempo encoder.
            // Wrapper calls the set_bpm adjustment. logical input handled via the APC40MKII library
            this->tempo_knob_input = new APC40TempoKnobWrapper();

            // todo: shift support and remaining APC40 controls...
        }

        FLASHMEM 
        virtual void setup_callbacks() override {
            //behaviour_apc40mkii_instance = this;
            if (!is_connected()) return;

            this->device->setHandleControlChange(apc40mkii_control_change);
            this->device->setHandleNoteOn(apc40mkii_note_on);
            this->device->setHandleNoteOff(apc40mkii_note_off);
        };

        virtual void send_sysex_command(byte message_identifier, int16_t size, const byte *data) {
            this->apc_controller.device.send_sysex_command(message_identifier, size, data);
        }

        FLASHMEM
        virtual void init() override {
            DeviceBehaviourUSBBase::init();

            this->apc_controller.onPlayPressed = [this] {
                if (playing)
                    clock_stop();
                else
                    clock_continue();
                this->apc_controller.setPlayState(playing);
            };
            this->apc_controller.onRecordPressed = [this] {
                this->set_record_enabled(!transport_state.record_enabled);
            };
            // the SESSION button toggles whether the APC40 takes part in MIDI Learn
            this->apc_controller.onSessionPressed = [this] {
                #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                    this->synchronize_midi_learn_state();
                    this->apc_controller.setMIDILearnDeviceState(!this->apc_controller.midiLearnDeviceState);
                #endif
                if (this->on_session_pressed)
                    this->on_session_pressed();
            };
            #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                this->apc_controller.setMillisProvider([] { return millis(); });
                this->apc_controller.onLearnCandidate = [this](const APC40ControlEvent& event) {
                    const bool assigned = parameter_manager->propose_midi_learn(
                        this->apc_control_inputs.resolve(event.control)
                    );
                    this->synchronize_midi_learn_state();
                    return assigned;
                };
                this->synchronize_midi_learn_state();
            #endif

            for (auto &bank_inputs : this->track_knob_inputs) {
                // TODO: why do we do this?
                // Loop through each input in the bank and call its loop method.
                // This ensures that any internal state or processing for the input is updated regularly.
                for (auto *input : bank_inputs) {
                    input->loop();
                }
            }
            #ifdef ENABLE_APC40_DEVICE_KNOBS
                for (auto &bank_inputs : this->device_knob_inputs) {
                    for (auto *input : bank_inputs) {
                        input->loop();
                    }
                }
            #endif

            this->apc_controller.onCueEncoderDelta = [this](int16_t delta) {
                this->cue_knob_input->apply_delta(delta);
            };
            this->apc_controller.onTempoEncoderDelta = [this](int16_t delta) {
                this->tempo_knob_input->apply_delta(delta);
            };
            #ifdef ENABLE_APC40_EUCLIDEAN_DEVICE_KNOBS
                this->apc_controller.onDeviceKnobChanged = [this](uint8_t bank, uint8_t knob, uint8_t value) {
                    this->handle_device_knob(bank, knob, value);
                };
                // the device bank buttons choose the knob page; session_loop() shows what the knobs now do
                this->apc_controller.onDeviceBankSelected = [](uint8_t bank) {
                    session_lanes.select_knob_page(bank);
                };
            #endif

            this->apc_controller.onTrackFaderChanged = [this](uint8_t track, uint8_t value) {
                if (track < 8 && this->track_fader_inputs[track] != nullptr) {
                    this->track_fader_inputs[track]->receive_control_change(
                        APC40MKII::tracks::CC_FADER, 
                        value,
                        track + 1
                    );
                }
            };

            this->synchronize_transport_state();
            this->apc_transport.set_device(this->device);
            this->apc_controller.init();

            #ifdef ENABLE_PROGRESSION
                this->update_scene_launch_leds(true);
            #endif
            #ifdef ENABLE_SESSION
                this->update_lane_select_leds(true);
                this->update_lane_lock_leds(true);
            #endif
        }

        virtual void loop(uint32_t ticks) override {
            DeviceBehaviourUSBBase::loop(ticks);
            #ifdef ENABLE_APC40_PROBE
                if (this->probe_hold)
                    return;
            #endif
            #ifdef ENABLE_PROGRESSION
                this->update_scene_launch_leds();
            #endif
            #ifdef ENABLE_SESSION
                this->update_lane_select_leds();
                this->update_lane_lock_leds();
            #endif
            this->synchronize_transport_state();
            #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                this->synchronize_midi_learn_state();
            #endif
            #ifdef ENABLE_APC40_EUCLIDEAN_DEVICE_KNOBS
                this->update_device_knob_rings();
                #ifdef ENABLE_SCREEN
                    // knob-change flashes take the colour of the lane being edited
                    this->device_knob_feedback.colour = session_lanes.lane_colour(session_lanes.selected(), C_WHITE);
                #endif
                this->device_knob_feedback.flush();
            #endif
            this->apc_controller.loop();
        }

        virtual void disconnect_device() override {
            #ifdef ENABLE_PROGRESSION
                this->scene_buttons_held = 0;
            #endif
            #ifdef ENABLE_SESSION
                this->lane_leds_drawn = false;
            #endif
            this->apc40mkii_shift_held = false;
            #ifdef APC40_HAS_NOTE_INPUTS
                this->apc_control_inputs.release_note_inputs();
            #endif
            this->apc_transport.set_device(nullptr);
            DeviceBehaviourUSBBase::disconnect_device();
        }

        virtual void receive_note_on(byte inChannel, byte inNumber, byte inVelocity) override {
            #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                this->synchronize_midi_learn_state();
            #endif

            
            #ifdef ENABLE_PROGRESSION
                bool learning = false;
                #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                    learning = parameter_manager->is_midi_learn_active() &&
                        this->apc_controller.midiLearnDeviceState;
                #endif
                this->handle_scene_button(inChannel, inNumber, inVelocity != 0, learning);
            #endif
            if (inNumber == NOTE_BUTTON_SHIFT)
                this->apc40mkii_shift_held = inVelocity != 0;
            #ifdef ENABLE_SESSION
                this->handle_track_select(inChannel, inNumber, inVelocity != 0);
                this->handle_record_arm(inChannel, inNumber, inVelocity != 0);
            #endif
            this->apc_transport.receiveMidiMessage(0x90, inChannel, inNumber, inVelocity);
            #ifdef APC40_HAS_NOTE_INPUTS
                this->update_note_parameter_inputs(
                    inChannel, inNumber,
                    inVelocity == 0 ? APC40InputPhase::Release : APC40InputPhase::Press
                );
            #endif
            Debug_printf(F("apc40mkii_note_on for %i, %i, %i\n"), inChannel, inNumber, inVelocity);

            // if (inNumber==APC40_BUTTON_SHIFT) {
            //     apc40mkii_shift_held = true;            
            //     Serial.print("APC40MKII Shift button pressed\n");
            // }
            Debug_printf("APC40MKII Note On received: channel=%d, number=%d, value=%d\n", inChannel, inNumber, inVelocity);
        }

        virtual void receive_note_off(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity) override {
            if (inNumber == NOTE_BUTTON_SHIFT)
                this->apc40mkii_shift_held = false;
            #ifdef ENABLE_PROGRESSION
                this->handle_scene_button(inChannel, inNumber, false, false);
            #endif
            this->apc_transport.receiveMidiMessage(0x80, inChannel, inNumber, inVelocity);
            #ifdef APC40_HAS_NOTE_INPUTS
                this->update_note_parameter_inputs(inChannel, inNumber, APC40InputPhase::Release);
            #endif
            // if (inNumber==APC40_BUTTON_SHIFT) {
            //     apc40mkii_shift_held = false;
            //     Serial.print("APC40MKII Shift button released\n");
            // }
            Debug_printf("APC40MKII Note Off received: channel=%d, number=%d, value=%d\n", inChannel, inNumber, inVelocity);
        }

        virtual void receive_control_change(uint8_t channel, uint8_t number, uint8_t value) override {
            Debug_printf("APC40MKII CC received: channel=%d, number=%d, value=%d\n", channel, number, value);
            #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                // @@TODO: not sure we need this or here either?
                this->synchronize_midi_learn_state();
            #endif

            // so this will pick up the actual messages sent from the hardware, then sends to the 
            // APC40MKII transport to handle things like banked encoders.
            // the apc40mkii will then process the message accordingly and update the relevant 
            // APC40LogicalKnobParameterInput controls directly..

            // pass anything not handled by the APC40MKII transport to the regular MIDI CC input chain
            if (!this->apc_transport.receiveMidiMessage(0xB0, channel, number, value)) {
                MIDI_CC_Source::update_parameter_inputs_cc(number, value, channel);
            }
        }
};

extern DeviceBehaviour_APC40MKII *behaviour_apc40mkii;

#endif