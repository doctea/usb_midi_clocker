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

#ifdef ENABLE_APC40_EUCLIDEAN_DEVICE_KNOBS
    #ifndef ENABLE_EUCLIDIAN
        #error "ENABLE_APC40_EUCLIDEAN_DEVICE_KNOBS requires ENABLE_EUCLIDIAN"
    #endif
    // device knobs edit Euclidean base values directly, so they are not also modulation sources
    #undef ENABLE_APC40_DEVICE_KNOBS
    #include "behaviours/behaviour_euclidianrhythms.h"
    #include "menu_direct_control_feedback.h"
#endif

#ifdef ENABLE_PARAMETERS
    #define APC40_ENABLE_PARAMETERS 1
#endif

#include "behaviours/behaviour_base_usb.h"
#include "usb/multi_usb_handlers.h"
#include "clock.h"
#include "transport_state.h"
#ifdef ENABLE_SESSION
    #include "session_controller.h"
#endif
#include <APC40Controller.h>
#include <APC40Transport.h>
#include <APC40Constants.h>
#ifdef ENABLE_PROGRESSION
    #include "arranger.h"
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

            // device bank N edits patterns 2N and 2N+1; knobs 1-4 and 5-8 are steps, pulses, rotation, duration
            static EuclidianPattern *get_device_knob_pattern(uint8_t bank, uint8_t knob) {
                if (behaviour_euclidianrhythms == nullptr || bank >= 8 || knob >= 8)
                    return nullptr;
                return behaviour_euclidianrhythms->get_pattern(bank * 2 + knob / 4);
            }

            static const DirectControl *get_device_knob_control(const EuclidianPattern &pattern, uint8_t knob) {
                return pattern.get_direct_control(knob % 4);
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

            void handle_device_knob(uint8_t bank, uint8_t knob, uint8_t value) {
                EuclidianPattern *pattern = get_device_knob_pattern(bank, knob);
                if (pattern == nullptr) return;
                const DirectControl *control = get_device_knob_control(*pattern, knob);
                if (control == nullptr) return;
                if (control->set(*pattern, device_knob_to_value(*control, *pattern, value)))
                    this->device_knob_feedback.report_change(*pattern, *control);
            }

            void report_device_knob_mapping(uint8_t bank) {
                DirectControlSlot slots[8];
                for (uint8_t knob = 0; knob < 8; ++knob) {
                    EuclidianPattern *pattern = get_device_knob_pattern(bank, knob);
                    if (pattern != nullptr)
                        slots[knob] = DirectControlSlot(pattern, get_device_knob_control(*pattern, knob));
                }
                this->device_knob_feedback.report_mapping(APC40Controller::getDeviceBankName(bank), slots, 8);
            }

            // only move a ring when its position no longer maps to the model value, so turning isn't fought
            void update_device_knob_rings() {
                for (uint8_t bank = 0; bank < 8; ++bank) {
                    for (uint8_t knob = 0; knob < 8; ++knob) {
                        EuclidianPattern *pattern = get_device_knob_pattern(bank, knob);
                        if (pattern == nullptr) continue;
                        const DirectControl *control = get_device_knob_control(*pattern, knob);
                        if (control == nullptr) continue;
                        const double value = control->get(*pattern);
                        const uint8_t ring = value_to_device_knob(*control, *pattern, value);
                        const APC40ControlId id {APC40ControlKind::DeviceKnob, bank, knob};
                        APC40VirtualEncoderState state;
                        if (!this->apc_controller.getKnobState(id, state)) continue;
                        if (
                            state.ringMode == APC40EncoderRingMode::Automatic
                            && (state.value == ring || device_knob_to_value(*control, *pattern, state.value) == value)
                        ) continue;
                        state.value = ring;
                        state.polarity = APC40EncoderPolarity::Unipolar;
                        state.ringMode = APC40EncoderRingMode::Automatic;
                        this->apc_controller.setKnobState(id, state);
                    }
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
            #ifdef ENABLE_SESSION
                this->apc_controller.setSessionState(session_page_selected());
                if (session_controller.learn_target()) {
                    this->apc_controller.setRecordState(!session_controller.learn_armed() ||
                        (static_cast<uint32_t>(millis() - session_learn_started) / 250) % 2 == 0);
                    return;
                }
            #endif
            this->apc_controller.setRecordState(transport_state.record_enabled);
        }

        #ifdef ENABLE_SESSION
            uint32_t session_learn_started = 0;
            uint8_t track_select_held = 0;
            uint8_t track_select_consumed = 0;
            uint64_t session_grid_held = 0;
            uint64_t session_grid_consumed = 0;
            uint8_t quantize_held = 0;
            uint8_t quantize_led_mode = 255;
            uint8_t lane_solo_held = 0;
            uint8_t lane_action_held = 0;
            bool session_shift_held = false;
            uint32_t session_surface_revision = 0;
            int16_t session_surface_scene = -1;
            int16_t session_surface_lane = -1;

            // APC pad/track actions are Session gestures only while Session owns the surface.
            void update_quantize_leds(bool force = false) {
                if (!apc_controller.device.isConnected()) return;

                const auto mode = session_controller.quantize_mode();
                const uint8_t mode_index = static_cast<uint8_t>(mode);

                if (!force && quantize_led_mode == mode_index) return;

                for (uint8_t index = 0; index < 8; ++index) {
                    apc_controller.feedback.setButtonLED(
                        APC40MKII::device::NOTE_BUTTON_1 + index,
                        1,
                        index == mode_index ? 1 : 0
                    );
                }
                quantize_led_mode = mode_index;
            }

            bool handle_session_quantize(uint8_t channel, uint8_t note, bool pressed) {
                if (
                    channel != 1
                    || note < APC40MKII::device::NOTE_BUTTON_1
                    || note > APC40MKII::device::NOTE_BUTTON_8
                    || !session_focus_enabled()
                ) return false;

                const uint8_t index = note - APC40MKII::device::NOTE_BUTTON_1;
                const uint8_t mask = 1u << index;
                if (!pressed) {
                    const bool consumed = (quantize_held & mask) != 0;
                    quantize_held &= ~mask;
                    return consumed;
                }
                if (quantize_held & mask) return true;
                quantize_held |= mask;

                const auto mode = static_cast<SessionController::QuantizeMode>(index);
                if (session_controller.quantize_mode() == mode) {
                    update_quantize_leds(true);
                    return true;
                }
                if (!session_controller.set_quantize_mode(mode)) return true;
                update_quantize_leds(true);
                session_report_status(SessionController::quantize_label(mode), true);
                return true;
            }

            uint8_t target_led_colour(uint8_t lane) const {
                const uint16_t rgb565 = session_controller.lane_led_colour(lane);
                if (rgb565 == 0) return 0;
                const uint8_t red = (rgb565 >> 11) & 31u;
                const uint8_t green = (rgb565 >> 5) & 63u;
                const uint8_t blue = rgb565 & 31u;
                if (red >= 18 && red >= green / 2 && red >= blue * 2) return 2;
                if (green >= 24 && green >= red * 2) return 1;
                return 3;
            }

            uint8_t target_led_velocity(uint8_t lane) const {
                const uint16_t rgb565 = session_controller.lane_led_colour(lane);
                if (rgb565 == 0) return 21;
                const uint8_t red = ((rgb565 >> 11) & 31u) * 255u / 31u;
                const uint8_t green = ((rgb565 >> 5) & 63u) * 255u / 63u;
                const uint8_t blue = (rgb565 & 31u) * 255u / 31u;
                static const uint8_t velocities[] = {4,5,8,9,12,13,17,18,21,22,25,26,29,33,34,37,40,44,48,52,57,58};
                static const uint8_t reds[] = {255,255,255,255,255,255,136,84,76,0,76,76,76,76,0,76,76,76,255,255,255,30};
                static const uint8_t greens[] = {76,0,189,189,255,255,255,255,255,255,255,255,195,195,169,136,76,76,76,76,255,30};
                static const uint8_t blues[] = {76,0,108,108,76,76,76,76,76,76,94,85,183,255,255,255,255,255,255,255,255,30};
                uint32_t best = 0xffffffffu;
                uint8_t best_velocity = 21;
                for (uint8_t index = 0; index < sizeof(velocities); ++index) {
                    const int dr = (int)red - reds[index];
                    const int dg = (int)green - greens[index];
                    const int db = (int)blue - blues[index];
                    const uint32_t distance = (uint32_t)(dr * dr + dg * dg + db * db);
                    if (distance < best) {
                        best = distance;
                        best_velocity = velocities[index];
                    }
                }
                return best_velocity;
            }

            void update_session_surface_leds(bool force = false) {
                const uint32_t revision = session_controller.revision();
                const int16_t scene = session_controller.selected_scene();
                const int16_t lane = session_controller.selected_lane();
                if (
                    !force
                    && revision == session_surface_revision
                    && scene == session_surface_scene
                    && lane == session_surface_lane
                ) return;
                if (!apc_controller.device.isConnected()) return;

                const uint8_t scene_bank = static_cast<uint8_t>(scene / 5 * 5);
                for (uint8_t lane_index = 0; lane_index < SessionController::lane_count; ++lane_index) {
                    const uint8_t channel = lane_index;
                    const uint8_t target_colour = target_led_colour(lane_index);
                    apc_controller.feedback.setButtonLED(
                        APC40MKII::tracks::BUTTON_SELECTOR,
                        channel,
                        lane_index == lane
                            ? (target_colour != 0 ? target_colour : 1)
                            : (session_controller.lane_available(lane_index) ? (target_colour != 0 ? target_colour : 2) : 0)
                    );
                    const auto lane_mode = session_controller.lane_mode(lane_index);
                    uint8_t solo_colour = 0;
                    if (lane_mode == SessionController::LaneMode::Solo) solo_colour = 1;
                    else if (lane_mode == SessionController::LaneMode::Muted) solo_colour = 2;
                    apc_controller.feedback.setButtonLED(
                        APC40MKII::tracks::BUTTON_SOLO,
                        channel,
                        solo_colour
                    );
                    apc_controller.feedback.setButtonLED(
                        APC40MKII::tracks::BUTTON_ACTIVATOR,
                        channel,
                        session_controller.active_scene(lane_index) == SessionController::unassigned ? 0 : 1
                    );
                    const bool queued_stop = session_controller.stop_pending()
                        && session_controller.queued_lane() == lane_index;
                    if (queued_stop)
                        apc_controller.feedback.setButtonBlink(APC40MKII::scene::BUTTON_CLIP_STOP, channel, 2);
                    else
                        apc_controller.feedback.setButtonLED(
                            APC40MKII::scene::BUTTON_CLIP_STOP,
                            channel,
                            session_controller.active_scene(lane_index) == SessionController::unassigned ? 0 : 2
                        );
                }

                for (uint8_t row = 0; row < 5; ++row) {
                    const uint8_t actual_scene = scene_bank + row;
                    for (uint8_t lane_index = 0; lane_index < SessionController::lane_count; ++lane_index) {
                        const uint8_t note = 32 - row * 8 + lane_index;
                        const bool queued_launch = session_controller.recall_pending()
                            && !session_controller.stop_pending()
                            && session_controller.queued_scene() == actual_scene
                            && session_controller.queued_lane() == lane_index;
                        if (queued_launch) {
                            apc_controller.feedback.setClipBlink(note, 2);
                            continue;
                        }
                        if (session_controller.active_scene(lane_index) == actual_scene)
                            apc_controller.feedback.setButtonLED(note, 0, 5);
                        else if (session_controller.cell_available(actual_scene, lane_index))
                            apc_controller.feedback.setButtonLED(note, 0, target_led_velocity(lane_index));
                        else if (lane_index == lane && actual_scene == scene)
                            apc_controller.feedback.setButtonLED(note, 0, 13);
                        else
                            apc_controller.feedback.setButtonLED(note, 0, 0);
                    }
                }

                session_surface_revision = revision;
                session_surface_scene = scene;
                session_surface_lane = lane;
            }

            bool handle_session_lane_solo(uint8_t channel, uint8_t note, bool pressed) {
                if (
                    channel < 1
                    || channel > SessionController::lane_count
                    || note != APC40MKII::tracks::BUTTON_SOLO
                ) return false;

                const uint8_t lane = channel - 1;
                const uint8_t mask = 1u << lane;
                if (!pressed) {
                    const bool consumed = (lane_solo_held & mask) != 0;
                    lane_solo_held &= ~mask;
                    return consumed;
                }
                if (lane_solo_held & mask) return true;
                lane_solo_held |= mask;

                const SessionController::LaneMode previous = session_controller.lane_mode(lane);
                SessionController::LaneMode next = SessionController::LaneMode::Normal;
                if (session_shift_held) {
                    next = previous == SessionController::LaneMode::Muted
                        ? SessionController::LaneMode::Normal
                        : SessionController::LaneMode::Muted;
                } else {
                    next = previous == SessionController::LaneMode::Solo
                        ? SessionController::LaneMode::Normal
                        : SessionController::LaneMode::Solo;
                }
                session_controller.set_lane_mode(lane, next);

                char message[32];
                if (next == SessionController::LaneMode::Solo)
                    snprintf(message, sizeof(message), "Lane %u solo", (unsigned)lane + 1);
                else if (next == SessionController::LaneMode::Muted)
                    snprintf(message, sizeof(message), "Lane %u mute", (unsigned)lane + 1);
                else
                    snprintf(message, sizeof(message), "Lane %u normal", (unsigned)lane + 1);
                session_report_status(message, true);
                update_session_surface_leds(true);
                return true;
            }

            bool handle_session_lane_action(uint8_t channel, uint8_t note, bool pressed) {
                if (
                    channel < 1
                    || channel > SessionController::lane_count
                    || (note != APC40MKII::tracks::BUTTON_ACTIVATOR
                        && note != APC40MKII::scene::BUTTON_CLIP_STOP)
                ) return false;

                const uint8_t lane = channel - 1;
                const uint8_t mask = 1u << lane;
                if (!pressed) {
                    const bool consumed = (lane_action_held & mask) != 0;
                    lane_action_held &= ~mask;
                    return consumed;
                }
                if (lane_action_held & mask) return true;
                lane_action_held |= mask;

                if (note == APC40MKII::scene::BUTTON_CLIP_STOP) {
                    if (session_controller.active_scene(lane) == SessionController::unassigned) {
                        session_report_status("Lane inactive", false, true);
                    } else {
                        request_session_recall(true);
                    }
                    return true;
                }

                const uint8_t active = session_controller.active_scene(lane);
                if (active != SessionController::unassigned) {
                    request_session_recall(true);
                } else if (
                    session_controller.lane_launch_available(lane)
                    && session_controller.cell_available(session_controller.selected_scene(), lane)
                ) {
                    request_session_recall(false);
                } else {
                    session_report_status(
                        session_controller.lane_mode(lane) == SessionController::LaneMode::Muted
                            ? "Lane muted"
                            : "Clip unavailable", false, true);
                }
                return true;
            }

            bool handle_session_shift(uint8_t channel, uint8_t note, bool pressed) {
                if (channel != 1 || note != NOTE_BUTTON_SHIFT)
                    return false;
                if (pressed) session_shift_held = true;
                else session_shift_held = false;
                return true;
            }

            bool session_focus_enabled() const {
                if (!session_page_selected() || session_controller.learn_target()) return false;
                #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                    if (parameter_manager->is_midi_learn_active()) return false;
                #endif
                return true;
            }

            // Maps 5 Scene rows x 8 lanes; bank controls move the selected five-row window.
            bool handle_session_grid(uint8_t channel, uint8_t note, bool pressed) {
                if (channel != 1) return false;

                constexpr uint8_t rows = 5;
                constexpr uint8_t lanes = SessionController::lane_count;
                constexpr uint8_t pad_count = rows * lanes;
                uint8_t control;
                
                if (note <= APC40MKII::scene::CLIP_LAUNCH_1_8) 
                    control = note;
                else if (note == APC40MKII::device::NOTE_BUTTON_BANK_SELECT_UP) 
                    control = pad_count;
                else if (note == APC40MKII::device::NOTE_BUTTON_BANK_SELECT_DOWN) 
                    control = pad_count + 1;
                else 
                    return false;

                const uint64_t mask = uint64_t{1} << control;

                const bool consumed = (session_grid_consumed & mask) != 0;
                if (!pressed) {
                    session_grid_held &= ~mask;
                    session_grid_consumed &= ~mask;
                    return consumed;
                }

                const bool focusing = session_focus_enabled();
                if (session_grid_held & mask) return consumed || focusing;
                session_grid_held |= mask;

                if (!focusing) {
                    if (control >= pad_count) return false;

                    session_grid_consumed |= mask;

                    const int row = rows - 1 - control / lanes;
                    const uint8_t lane = control % lanes;
                    const uint8_t scene_bank = static_cast<uint8_t>(session_controller.selected_scene() / rows * rows);
                    const uint8_t target_scene = scene_bank + row;

                    if (target_scene >= SessionController::scene_count) 
                        return true;

                    if (session_controller.active_scene(lane) == target_scene) {
                        request_session_recall(true);
                    } else if (
                        session_controller.lane_launch_available(lane)
                        && session_controller.cell_available(target_scene, lane)
                    ) {
                        request_session_recall(false);
                    } else {
                        session_report_status(
                            session_controller.lane_mode(lane) == SessionController::LaneMode::Muted
                                ? "Lane muted" : "Clip unavailable", false, true);
                    }

                    return true;
                }

                session_grid_consumed |= mask;
                const int scene = session_controller.selected_scene();
                const uint8_t previous_lane = session_controller.selected_lane();

                if (control < pad_count) {
                    const int row = rows - 1 - control / lanes;
                    session_controller.focus(scene / rows * rows + row, control % lanes);
                } else {
                    const int next = scene + (control == pad_count ? -rows : rows);
                    if (next >= 0 && next < SessionController::scene_count)
                        session_controller.focus(next, session_controller.selected_lane());
                }
                if (
					scene != session_controller.selected_scene()
					|| previous_lane != session_controller.selected_lane()
				) {
					session_report_focus(true);
				}
                return true;
            }

            // In learn mode a track button assigns the queued target to that lane.
            bool handle_session_track_select(uint8_t channel, uint8_t note, bool pressed) {
                if (
                    note != APC40MKII::tracks::BUTTON_SELECTOR 
                    || channel < 1 
                    || channel > SessionController::lane_count
                ) return false;

                const uint8_t lane = channel - 1;
                const uint8_t mask = 1u << lane;
                const bool consumed = (track_select_consumed & mask) != 0;

                if (!pressed) {
                    track_select_held &= ~mask;
                    track_select_consumed &= ~mask;
                    return consumed;
                }
                const bool learning = session_controller.learn_armed();
                const bool focusing = session_focus_enabled();

                if (track_select_held & mask)
                    return consumed || learning || focusing;
                track_select_held |= mask;

                if (!learning && !focusing)
                    return false;

                track_select_consumed |= mask;
                if (!learning) {
                    const uint8_t previous_lane = session_controller.selected_lane();
                    session_controller.focus(session_controller.selected_scene(), lane);
                    if (previous_lane != session_controller.selected_lane()) {
						session_report_focus(false);
					}
                    return true;
                }
                
                const auto result = session_controller.learn_lane(lane);
                session_report_status(
                    result == SessionController::Result::Ok ? 
                        "Lane assigned" :
                        "Target belongs to another lane", result == SessionController::Result::Ok
                    );
                if (result == SessionController::Result::Ok) request_session_page();
                this->synchronize_transport_state();
                #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                    this->synchronize_midi_learn_state();
                #endif
                return true;
            }
        #endif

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
            // Record is learn-arm/cancel during lane learn, otherwise empty-cell capture on Session.
            this->apc_controller.onRecordPressed = [this] {
                #ifdef ENABLE_SESSION
                    if (session_controller.learn_target()) {
                        if (session_controller.learn_armed()) {
                            session_controller.cancel_target_learn();
                            session_report_status("Lane learn cancelled", true);
                        } else {
                            session_controller.arm_target_learn();
                            session_learn_started = millis();
                            session_report_status("Press Track Select", true);
                        }
                        this->synchronize_transport_state();
                        #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                            this->synchronize_midi_learn_state();
                        #endif
                        return;
                    }
                #endif
                #if defined(ENABLE_SESSION) && defined(ENABLE_PARAMETERS_MIDI_LEARN)
                    this->synchronize_midi_learn_state();
                    if (parameter_manager->is_midi_learn_active()) {
                        this->apc_controller.setMIDILearnDeviceState(!this->apc_controller.midiLearnDeviceState);
                        return;
                    }
                #endif
                #ifdef ENABLE_SESSION
                    if (session_page_selected()) {
                        request_session_capture(false);
                        return;
                    }
                #endif
                this->set_record_enabled(!transport_state.record_enabled);
            };
            // SESSION cancels learn and requests the menu page; it does not launch a Clip.
            this->apc_controller.onSessionPressed = [this] {
                #ifdef ENABLE_SESSION
                    session_controller.cancel_target_learn();
                    #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                        parameter_manager->stop_midi_learn();
                        this->synchronize_midi_learn_state();
                    #endif
                    this->synchronize_transport_state();
                    request_session_page();
                #elif defined(ENABLE_PARAMETERS_MIDI_LEARN)
                    this->synchronize_midi_learn_state();
                    this->apc_controller.setMIDILearnDeviceState(!this->apc_controller.midiLearnDeviceState);
                #endif
                if (this->on_session_pressed)
                    this->on_session_pressed();
            };
            #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                #ifdef ENABLE_SESSION
                    this->apc_controller.setMIDILearnTransportButton(APC40Controller::MIDILearnTransportButton::Record);
                #endif
                this->apc_controller.setMillisProvider([] { return millis(); });
                this->apc_controller.onLearnCandidate = [this](const APC40ControlEvent& event) {
                    #ifdef ENABLE_SESSION
                        if (event.control.kind == APC40ControlKind::Button
                                && event.control.index == APC40MKII::transport::NOTE_BUTTON_SESSION) return false;
                    #endif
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
                this->apc_controller.onDeviceBankSelected = [this](uint8_t bank) {
                    this->report_device_knob_mapping(bank);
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

            #ifdef ENABLE_SESSION
                update_quantize_leds(true);
                update_session_surface_leds(true);
            #endif
            #ifdef ENABLE_PROGRESSION
                this->update_scene_launch_leds(true);
            #endif
        }

        virtual void loop(uint32_t ticks) override {
            DeviceBehaviourUSBBase::loop(ticks);
            #ifdef ENABLE_SESSION
                update_quantize_leds();
                update_session_surface_leds();
            #endif
            #ifdef ENABLE_PROGRESSION
                this->update_scene_launch_leds();
            #endif
            this->synchronize_transport_state();
            #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                this->synchronize_midi_learn_state();
            #endif
            #ifdef ENABLE_APC40_EUCLIDEAN_DEVICE_KNOBS
                this->update_device_knob_rings();
                this->device_knob_feedback.flush();
            #endif
            this->apc_controller.loop();
        }

        virtual void disconnect_device() override {
            #ifdef ENABLE_SESSION
                track_select_held = track_select_consumed = 0;
                session_grid_held = session_grid_consumed = 0;
                quantize_held = 0;
                quantize_led_mode = 255;
                lane_solo_held = 0;
                lane_action_held = 0;
                session_shift_held = false;
                session_surface_revision = 0;
                session_surface_scene = -1;
                session_surface_lane = -1;
                if (session_controller.cancel_target_learn())
                    session_report_status("Lane learn cancelled: APC40 disconnected", false);
            #endif
            #ifdef ENABLE_PROGRESSION
                this->scene_buttons_held = 0;
            #endif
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

            #ifdef ENABLE_SESSION
                if (   this->handle_session_quantize(inChannel, inNumber, inVelocity != 0) 
                    || this->handle_session_shift(inChannel, inNumber, inVelocity != 0) 
                    || this->handle_session_lane_solo(inChannel, inNumber, inVelocity != 0) 
                    || this->handle_session_lane_action(inChannel, inNumber, inVelocity != 0) 
                    || this->handle_session_track_select(inChannel, inNumber, inVelocity != 0) 
                    || this->handle_session_grid(inChannel, inNumber, inVelocity != 0)
                ) return;
            #endif
            
            #ifdef ENABLE_PROGRESSION
                bool learning = false;
                #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                    learning = parameter_manager->is_midi_learn_active() &&
                        this->apc_controller.midiLearnDeviceState;
                #endif
                #ifdef ENABLE_SESSION
                    learning = learning || session_controller.learn_armed();
                #endif
                this->handle_scene_button(inChannel, inNumber, inVelocity != 0, learning);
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
            #ifdef ENABLE_SESSION
                if (this->handle_session_quantize(inChannel, inNumber, false) 
                    || this->handle_session_shift(inChannel, inNumber, false) 
                    || this->handle_session_lane_solo(inChannel, inNumber, false) 
                    || this->handle_session_lane_action(inChannel, inNumber, false) 
                    || this->handle_session_track_select(inChannel, inNumber, false) 
                    || this->handle_session_grid(inChannel, inNumber, false)
                ) return;
            #endif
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