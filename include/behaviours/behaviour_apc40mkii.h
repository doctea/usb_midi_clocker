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

#ifdef ENABLE_APC40_LANE_KNOBS
    #ifndef ENABLE_SESSION
        #error "ENABLE_APC40_LANE_KNOBS requires ENABLE_SESSION (the device knobs follow the selected lane)"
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
    #include "session/session_scenes.h"
    #include "session/session_scene_context.h"
#endif
#ifdef ENABLE_SESSION
    #include "session/session_lanes.h"
    #include "session/session_mutes.h"
#endif
#if defined(ENABLE_SESSION) && !defined(ENABLE_APC40_CLIP_PADS)
    // the pads store and launch Session clips (with ENABLE_APC40_CLIP_PADS they're modulation sources)
    #define APC40_SESSION_CLIPS
    #include "session/session_clips.h"
    #include <APC40Palette.h>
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
            uint8_t scene_offset = 0;      // the section on the top Scene Launch button
            uint8_t scene_flashed_offset = 0;
            // Scene Launch long presses (session/launch_button.h); the section each button was pressed on
            LaunchButton scene_launch_buttons[APC40MKII::scene::NUM_SCENE_ROWS];
            int8_t scene_launch_sections[APC40MKII::scene::NUM_SCENE_ROWS] = {};
            // false: Stop All Clips was held, so the section only, not that row's clips
            bool scene_launch_with_clips[APC40MKII::scene::NUM_SCENE_ROWS] = {};
            uint8_t scene_buttons_held = 0;
            bool clip_stop_all_held = false;
            int8_t scene_led_current = -2;
            int8_t scene_led_pending = -2;
            int8_t scene_led_offset = -1;
            bool scene_led_unstored = false;

            // For `apc scene`: the last button the APC40 sent, and what became of the last Scene Launch press
            uint8_t last_note_channel = 0;
            uint8_t last_note_number = 0;
            uint32_t last_note_count = 0;
            uint32_t scene_press_count = 0;
            const char* scene_press_result = "none yet";

            // Scene Launch lights (see VERIFIED_BEHAVIOUR.md in the apc40mkii library): the MIDI channel
            // picks the effect, the velocity the palette colour.
            static constexpr uint8_t scene_channel_solid = 0;
            static constexpr uint8_t scene_channel_blink = 14;     // blinks every beat, in time with the clock
            static constexpr uint8_t scene_channel_blink_slow = 15;   // every half note: queued for 2 phrases
            static constexpr uint8_t scene_channel_pulse_slow = 10;   // playing, with modulation not stored
            static constexpr uint8_t scene_colour_other = 1;       // dark grey: a section to choose
            static constexpr uint8_t scene_colour_playing = 21;    // green

            void draw_scene_launch_led(uint8_t button, int8_t section) {
                const uint8_t note = APC40MKII::scene::SCENE_LAUNCH_ROW_1 + button;
                if (!scene_valid(section)) {
                    apc_controller.feedback.setButtonLED(note, scene_channel_solid, 0);
                    return;
                }
                switch (scene_led(section)) {
                    case SceneLed::current:
                        apc_controller.feedback.setButtonLED(note, scene_channel_solid, scene_colour_playing);
                        #ifdef SESSION_SCENE_CONTEXTS
                            // pulses: modulation differs from what's stored; Shift + Scene Launch stores it
                            if (
                                session_scene_unstored()
                                && session_scene_applied() == section
                            )
                                apc_controller.feedback.setButtonLED(note, scene_channel_pulse_slow, scene_colour_other);
                        #endif
                        return;
                    case SceneLed::queued:
                        // no solid colour first, so it blinks between green and off
                        apc_controller.feedback.setButtonLED(note, scene_channel_solid, 0);
                        apc_controller.feedback.setButtonLED(note, scene_channel_blink, scene_colour_playing);
                        return;
                    case SceneLed::queued_two_phrases:
                        apc_controller.feedback.setButtonLED(note, scene_channel_solid, 0);
                        apc_controller.feedback.setButtonLED(note, scene_channel_blink_slow, scene_colour_playing);
                        return;
                    case SceneLed::other:
                        apc_controller.feedback.setButtonLED(note, scene_channel_solid, scene_colour_other);
                        return;
                }
            }

            void update_scene_launch_leds(bool force = false) {
                if (
                    arranger == nullptr
                    || !apc_controller.device.isConnected()
                )
                    return;
                const int8_t current = scene_current();
                const int8_t pending = scene_queued();
                bool unstored = false;
                #ifdef SESSION_SCENE_CONTEXTS
                    unstored = session_scene_unstored();
                #endif
                if (
                    !force
                    && current == scene_led_current
                    && pending == scene_led_pending
                    && scene_offset == scene_led_offset
                    && unstored == scene_led_unstored
                )
                    return;
                for (uint8_t button = 0; button < APC40MKII::scene::NUM_SCENE_ROWS; ++button)
                    draw_scene_launch_led(button, scene_offset + button);
                scene_led_current = current;
                scene_led_pending = pending;
                scene_led_offset = scene_offset;
                scene_led_unstored = unstored;
            }

            #ifdef ENABLE_SCREEN
                // "Sections 3-7" over their short names; one message, replaced as the view scrolls
                void flash_scene_viewport() {
                    static constexpr uint32_t viewport_message_key = 0x5343524cu;   // "SCRL"
                    const uint8_t last = scene_offset + APC40MKII::scene::NUM_SCENE_ROWS - 1;
                    char text[MENU_FLASH_TEXT_MAX];
                    int used = snprintf(
                        text,
                        sizeof(text),
                        "Sections %u-%u\n",
                        static_cast<unsigned>(scene_offset + 1),
                        static_cast<unsigned>(last + 1)
                    );
                    for (uint8_t section = scene_offset; section <= last; ++section) {
                        if (
                            used < 0
                            || used >= static_cast<int>(sizeof(text))
                        )
                            break;
                        const char* separator = " ";
                        if (section == scene_offset)
                            separator = "";
                        used += snprintf(text + used, sizeof(text) - used, "%s%s", separator, get_section_name_short(section));
                    }
                    flash_scenes(text, viewport_message_key, true);
                }
            #endif

            // The Scene Launch button an id from the library's long presses is for, if any.
            static bool scene_launch_button(APC40ControlId id, uint8_t &button) {
                if (
                    id.kind != APC40ControlKind::Button
                    || id.bank != 0
                    || id.index < APC40MKII::scene::SCENE_LAUNCH_ROW_1
                    || id.index >= APC40MKII::scene::SCENE_LAUNCH_ROW_1 + APC40MKII::scene::NUM_SCENE_ROWS
                )
                    return false;
                button = id.index - APC40MKII::scene::SCENE_LAUNCH_ROW_1;
                return true;
            }

            bool scene_launch_held(APC40ControlId id) {
                uint8_t button;
                if (!scene_launch_button(id, button))
                    return false;
                scene_apply(
                    scene_launch_buttons[button].held(),
                    scene_launch_sections[button],
                    scene_launch_with_clips[button]
                );
                update_scene_launch_leds(true);
                return true;
            }

            bool scene_launch_released(APC40ControlId id, bool was_held) {
                uint8_t button;
                if (!scene_launch_button(id, button))
                    return false;
                scene_apply(
                    scene_launch_buttons[button].released(was_held),
                    scene_launch_sections[button],
                    scene_launch_with_clips[button]
                );
                update_scene_launch_leds(true);
                return true;
            }

            // Scene Launch: launches that section and its row of clips; with Stop All Clips held, the
            // section only. Shift + Scene Launch stores the scene's modulation; holding a Clip Stop
            // clears it. Bank Select scrolls.
            void handle_scene_button(uint8_t channel, uint8_t note, bool pressed, bool learning) {
                if (pressed) {
                    this->last_note_channel = channel;
                    this->last_note_number = note;
                    ++this->last_note_count;
                }
                if (channel != 1) return;

                if (note == APC40MKII::scene::BUTTON_CLIP_STOP_ALL) {
                    this->clip_stop_all_held = pressed;
                    return;
                }

                // buttons are numbered for the held-buttons mask: the scene rows, then bank up and down
                constexpr int bank_up_button = APC40MKII::scene::NUM_SCENE_ROWS;
                constexpr int bank_down_button = APC40MKII::scene::NUM_SCENE_ROWS + 1;
                int button = -1;

                if (
                    note >= APC40MKII::scene::SCENE_LAUNCH_ROW_1
                    && note <= APC40MKII::scene::SCENE_LAUNCH_ROW_1 + APC40MKII::scene::NUM_SCENE_ROWS - 1
                )
                    button = note - APC40MKII::scene::SCENE_LAUNCH_ROW_1;
                else if (note == APC40MKII::device::NOTE_BUTTON_BANK_SELECT_UP)
                    button = bank_up_button;
                else if (note == APC40MKII::device::NOTE_BUTTON_BANK_SELECT_DOWN)
                    button = bank_down_button;
                if (button < 0) return;

                const uint8_t mask = 1u << button;

                if (!pressed) {
                    scene_buttons_held &= ~mask;
                    return;
                }
                const bool scene_press = button < bank_up_button;
                if (scene_press)
                    ++this->scene_press_count;
                if (scene_buttons_held & mask) {
                    if (scene_press)
                        this->scene_press_result = "ignored: that button's release never arrived";
                    return;
                }
                scene_buttons_held |= mask;
                if (learning || arranger == nullptr) {
                    if (scene_press) {
                        this->scene_press_result = "ignored: no arranger";
                        if (learning)
                            this->scene_press_result = "ignored: MIDI learn is on";
                    }
                    return;
                }
                // Bank Select scrolls the Scene Launch buttons one section at a time
                if (button == bank_up_button) {
                    if (scene_offset > 0)
                        --scene_offset;
                } else if (button == bank_down_button) {
                    if (scene_offset + APC40MKII::scene::NUM_SCENE_ROWS < scene_count())
                        ++scene_offset;
                } else {
                    // the rules are in session/launch_button.h; the hold and release come from the
                    // library's long presses (see setup_long_presses())
                    const int8_t section = scene_offset + button;
                    if (!scene_valid(section)) {
                        this->scene_press_result = "ignored: no such section";
                        return;
                    }
                    #ifdef SESSION_SCENE_CONTEXTS
                        // these don't launch: the button's hold and release then do nothing
                        #ifdef APC40_SESSION_CLIPS
                            if (this->clip_stops_held != 0) {
                                this->clip_stop_used = true;     // so releasing the Clip Stop doesn't go home
                                session_scene_request_clear(section);
                                this->scene_press_result = "cleared modulation: Clip Stop was held";
                                return;
                            }
                        #endif
                        if (this->apc40mkii_shift_held) {
                            session_scene_request_store(section);
                            this->scene_press_result = "stored modulation: Shift was held";
                            return;
                        }
                    #endif
                    this->scene_press_result = "passed on to launch or cancel";
                    scene_launch_sections[button] = section;
                    scene_launch_with_clips[button] = !this->clip_stop_all_held;
                    scene_apply(
                        scene_launch_buttons[button].pressed(scene_queued() == section),
                        section,
                        scene_launch_with_clips[button]
                    );
                }
                update_scene_launch_leds(true);
            }
        #endif

        #ifdef ENABLE_SESSION
            static constexpr uint32_t lane_button_check_ms = 50;   // how often the lane buttons' lights are checked
            static constexpr uint32_t lane_button_flash_ms = 250;  // they can't blink by themselves, so flashing is done here
            static constexpr uint16_t long_press_ms = 400;         // Record Arm, Scene Launch and clip pads: a hold

            // The single-colour buttons with one LED per lane (the MIDI channel is the lane).
            enum LaneButtonRow : uint8_t {
                lane_select_row,       // Track Select
                lane_lock_row,         // Record Arm
                lane_mute_row,         // Activator
                lane_solo_row,         // Solo
                lane_clip_stop_row,    // Clip Stop
                lane_button_row_count
            };

            uint8_t drawn_lane_buttons[lane_button_row_count][SessionLanes::lane_count] = {};
            bool lane_buttons_drawn = false;       // false: send every LED next time
            bool lane_buttons_due = false;         // true: check on the next loop, e.g. after a press
            uint32_t lane_buttons_checked_at = 0;

            void draw_lane_button(uint8_t row, uint8_t lane, uint8_t state) {
                static const uint8_t notes[lane_button_row_count] = {
                    APC40MKII::tracks::BUTTON_SELECTOR,
                    APC40MKII::tracks::BUTTON_RECORD,
                    APC40MKII::tracks::BUTTON_ACTIVATOR,
                    APC40MKII::tracks::BUTTON_SOLO,
                    APC40MKII::scene::BUTTON_CLIP_STOP
                };
                if (
                    this->lane_buttons_drawn
                    && this->drawn_lane_buttons[row][lane] == state
                )
                    return;
                this->apc_controller.feedback.setButtonLED(notes[row], lane, state);
                this->drawn_lane_buttons[row][lane] = state;
            }

            // What each lane button's light shows:
            //   Track Select: the selected lane.
            //   Record Arm: solid = locked, flashing = frozen.
            //   Activator: on = the lane plays, off = muted (or nothing on the lane).
            //   Solo: on = soloed.
            //   Activator and Solo flash while a change waits for the bar.
            //   Clip Stop: on = a clip is playing, blinking = going home at the bar.
            // Locks can also change from menus or the APCMini, so the real state is checked regularly; only
            // changes are sent.
            void update_lane_button_leds(bool force = false) {
                if (!this->apc_controller.device.isConnected())
                    return;
                const uint32_t now = millis();
                if (
                    !force
                    && !this->lane_buttons_due
                    && this->lane_buttons_drawn
                    && (now - this->lane_buttons_checked_at) < lane_button_check_ms
                )
                    return;
                if (force)
                    this->lane_buttons_drawn = false;
                this->lane_buttons_checked_at = now;
                this->lane_buttons_due = false;
                uint8_t flash = 0;
                if ((now / lane_button_flash_ms) % 2 == 0)
                    flash = 1;

                for (uint8_t lane = 0; lane < SessionLanes::lane_count; ++lane) {
                    uint8_t selected = 0;
                    if (lane == session_lanes.selected())
                        selected = 1;
                    this->draw_lane_button(lane_select_row, lane, selected);

                    uint8_t locked = 0;
                    const LaneLock lock = session_lanes.lane_lock(lane);
                    if (lock == LaneLock::Locked)
                        locked = 1;
                    else if (lock == LaneLock::Frozen)
                        locked = flash;
                    this->draw_lane_button(lane_lock_row, lane, locked);

                    uint8_t active = 0;
                    if (
                        session_lanes.behaviour(lane) != nullptr
                        && !session_mutes.muted(lane)
                    )
                        active = 1;
                    if (session_mutes.mute_waiting(lane))
                        active = flash;
                    this->draw_lane_button(lane_mute_row, lane, active);

                    uint8_t soloed = 0;
                    if (session_mutes.soloed(lane))
                        soloed = 1;
                    if (session_mutes.solo_waiting(lane))
                        soloed = flash;
                    this->draw_lane_button(lane_solo_row, lane, soloed);

                    #ifdef APC40_SESSION_CLIPS
                        uint8_t clip_stop = 0;
                        if (session_clips.stop_queued(lane))
                            clip_stop = clip_stop_blink;
                        else if (session_clips.playing(lane))
                            clip_stop = 1;
                        this->draw_lane_button(lane_clip_stop_row, lane, clip_stop);
                    #endif
                }
                this->lane_buttons_drawn = true;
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
                this->lane_buttons_due = true;
            }

            #ifdef APC40_SESSION_CLIPS
                // Clip pads (docs/session-clips.md): the 5 pad rows show the clip rows that line up with the
                // Scene Launch buttons, so they scroll with them. The rules are in session/clip_lane.h.
                static constexpr uint8_t clip_pad_rows = APC40MKII::scene::NUM_SCENE_ROWS;
                static constexpr uint8_t clip_pad_count = clip_pad_rows * APC40MKII::NUM_TRACKS;
                static constexpr uint8_t clip_channel_solid = 0;
                static constexpr uint8_t clip_channel_blink = 14;      // blinks every beat: launches at the bar
                static constexpr uint8_t clip_channel_blink_slow = 15; // every half note: launches at the phrase
                static constexpr uint8_t clip_channel_pulse_slow = 10; // the slowest pulse: playing, but tweaked since
                static constexpr uint8_t clip_dim_percent = 35;        // stored pads: like the palette's dim colours
                static constexpr uint8_t clip_stop_blink = 2;          // Clip Stop's own tempo blink (see the lane buttons)
                static constexpr uint8_t not_drawn = 0xFF;

                // what each pad shows: its state and the lane's colour (0xFFFF = not drawn yet)
                uint16_t drawn_clip_pads[clip_pad_rows][SessionLanes::lane_count] = {};
                int8_t drawn_clip_offset = -1;
                bool clip_leds_drawn = false;
                // each lane's colour, and the palette colours for it
                uint16_t clip_colours_565[SessionLanes::lane_count] = {};
                uint8_t clip_colours_bright[SessionLanes::lane_count] = {};
                uint8_t clip_colours_dim[SessionLanes::lane_count] = {};
                bool clip_colours_known[SessionLanes::lane_count] = {};
                // the clip row each pad was pressed on, for its hold and release (the pads may have scrolled)
                int8_t clip_pad_pressed_rows[clip_pad_count] = {};
                // Clip Stop buttons held down (bit = lane), and whether Shift was held when each was pressed.
                // A pad pressed while any is held deletes that clip, and the Clip Stop then does nothing.
                uint8_t clip_stops_held = 0;
                uint8_t clip_stops_shifted = 0;
                bool clip_stop_used = false;

                // the clip row on the top pad row: the section on the top Scene Launch button
                int8_t clip_row_offset() const {
                    #ifdef ENABLE_PROGRESSION
                        return this->scene_offset;
                    #else
                        return 0;
                    #endif
                }

                // pad notes count up from the bottom row: 0-7 are the bottom row, 32-39 the top
                static uint8_t clip_pad_note(uint8_t pad_row, uint8_t lane) {
                    return ((clip_pad_rows - 1) - pad_row) * APC40MKII::NUM_TRACKS + lane;
                }

                // a pad stores (if empty, or with Shift) or launches at the next bar; with a Clip Stop held,
                // it deletes the clip (incoming channels are 1-based)
                void handle_clip_pad(uint8_t channel, uint8_t note, bool pressed) {
                    if (
                        channel != 1
                        || !pressed
                        || note >= clip_pad_rows * APC40MKII::NUM_TRACKS
                    )
                        return;
                    const uint8_t lane = note % APC40MKII::NUM_TRACKS;
                    const uint8_t pad_row = (clip_pad_rows - 1) - note / APC40MKII::NUM_TRACKS;
                    const int8_t row = this->clip_row_offset() + pad_row;
                    if (this->clip_stops_held != 0) {
                        this->clip_pad_pressed_rows[note] = ClipLane::none;   // its hold and release do nothing
                        this->clip_stop_used = true;
                        session_clips.request_clear(lane, row);
                        return;
                    }
                    this->clip_pad_pressed_rows[note] = row;
                    session_clips.press(lane, row, this->apc40mkii_shift_held);
                }

                // The clip pad an id from the library's long presses is for, if any.
                static bool clip_pad(APC40ControlId id, uint8_t &note) {
                    if (
                        id.kind != APC40ControlKind::Pad
                        || id.bank != 0
                        || id.index >= clip_pad_count
                    )
                        return false;
                    note = id.index;
                    return true;
                }

                // holding a pad launches at the next phrase instead of the next bar
                bool clip_pad_held(APC40ControlId id) {
                    uint8_t note;
                    if (!clip_pad(id, note))
                        return false;
                    session_clips.held(note % APC40MKII::NUM_TRACKS, this->clip_pad_pressed_rows[note]);
                    return true;
                }

                bool clip_pad_released(APC40ControlId id, bool was_held) {
                    uint8_t note;
                    if (!clip_pad(id, note))
                        return false;
                    session_clips.released(note % APC40MKII::NUM_TRACKS, this->clip_pad_pressed_rows[note], was_held);
                    return true;
                }

                // Clip Stop N: lane N goes home (how it was before its first clip) at the next bar.
                // Shift + Clip Stop N lets go: the lane keeps its sound and stops following clips.
                // Both happen on release, because holding Clip Stop and pressing pads deletes clips instead.
                void handle_clip_stop(uint8_t channel, uint8_t note, bool pressed) {
                    if (
                        note != APC40MKII::scene::BUTTON_CLIP_STOP
                        || channel < 1
                        || channel > SessionLanes::lane_count
                    )
                        return;
                    const uint8_t lane = channel - 1;
                    const uint8_t mask = 1u << lane;
                    if (pressed) {
                        this->clip_stops_held |= mask;
                        if (this->apc40mkii_shift_held)
                            this->clip_stops_shifted |= mask;
                        else
                            this->clip_stops_shifted &= ~mask;
                        return;
                    }
                    if (!(this->clip_stops_held & mask))
                        return;
                    this->clip_stops_held &= ~mask;
                    const bool used = this->clip_stop_used;
                    if (this->clip_stops_held == 0)
                        this->clip_stop_used = false;
                    if (used)
                        return;
                    if (this->clip_stops_shifted & mask)
                        session_clips.let_go(lane);
                    else
                        session_clips.stop(lane);
                    this->lane_buttons_due = true;
                }

                // The lane's colour as a palette colour: bright, or dim for stored pads.
                // Lane colours are screen pastels (e.g. 255,200,200), which all look near-white on the pads,
                // so the hue is kept and pushed to full strength first: pastel red becomes red.
                static uint8_t clip_palette_colour(uint16_t colour_565, uint8_t percent) {
                    static constexpr uint32_t grey_spread = 16;    // closer together than this: a grey, kept as is
                    uint32_t red = ((colour_565 >> 11) & 0x1F) * 255 / 31;
                    uint32_t green = ((colour_565 >> 5) & 0x3F) * 255 / 63;
                    uint32_t blue = (colour_565 & 0x1F) * 255 / 31;
                    const uint32_t highest = max(red, max(green, blue));
                    const uint32_t lowest = min(red, min(green, blue));
                    if (highest - lowest >= grey_spread) {
                        const uint32_t spread = highest - lowest;
                        red = (red - lowest) * 255 / spread;
                        green = (green - lowest) * 255 / spread;
                        blue = (blue - lowest) * 255 / spread;
                    }
                    return APC40MKII::palette::nearest(
                        red * percent / 100,
                        green * percent / 100,
                        blue * percent / 100
                    );
                }

                static uint16_t clip_lane_colour(uint8_t lane) {
                    #ifdef ENABLE_SCREEN
                        return session_lanes.lane_colour(lane, C_WHITE);
                    #else
                        (void)lane;
                        return 0xFFFF;     // white
                    #endif
                }

                // bright and dim: the lane's colour as palette colours
                void draw_clip_pad(uint8_t note, ClipPadState state, uint8_t bright, uint8_t dim) {
                    switch (state) {
                        case ClipPadState::empty:
                            this->apc_controller.feedback.setButtonLED(note, clip_channel_solid, 0);
                            return;
                        case ClipPadState::stored:
                            this->apc_controller.feedback.setButtonLED(note, clip_channel_solid, dim);
                            return;
                        case ClipPadState::queued:
                            // no solid colour first, so it blinks between the colour and off
                            this->apc_controller.feedback.setButtonLED(note, clip_channel_solid, 0);
                            this->apc_controller.feedback.setButtonLED(note, clip_channel_blink, bright);
                            return;
                        case ClipPadState::queued_phrase:
                            this->apc_controller.feedback.setButtonLED(note, clip_channel_solid, 0);
                            this->apc_controller.feedback.setButtonLED(note, clip_channel_blink_slow, bright);
                            return;
                        case ClipPadState::playing:
                            this->apc_controller.feedback.setButtonLED(note, clip_channel_solid, bright);
                            return;
                        case ClipPadState::playing_changed:
                            // pulses slowly between bright and dim: Shift + pad would keep the tweaks
                            this->apc_controller.feedback.setButtonLED(note, clip_channel_solid, bright);
                            this->apc_controller.feedback.setButtonLED(note, clip_channel_pulse_slow, dim);
                            return;
                    }
                }

                // Pads, in the lane's colour: off = empty, dim = stored, blinking = launches at the bar (slowly:
                // at the phrase or with a scene), bright = playing, pulsing = playing but tweaked since.
                // Only changes are sent.
                void update_clip_leds(bool force = false) {
                    if (!this->apc_controller.device.isConnected())
                        return;
                    const int8_t offset = this->clip_row_offset();
                    if (
                        force
                        || !this->clip_leds_drawn
                        || offset != this->drawn_clip_offset
                    ) {
                        memset(this->drawn_clip_pads, not_drawn, sizeof(this->drawn_clip_pads));
                        this->drawn_clip_offset = offset;
                        this->clip_leds_drawn = true;
                    }

                    for (uint8_t lane = 0; lane < SessionLanes::lane_count; ++lane) {
                        // the palette colours are only looked up again when the lane's colour changes
                        const uint16_t colour = clip_lane_colour(lane);
                        if (
                            !this->clip_colours_known[lane]
                            || this->clip_colours_565[lane] != colour
                        ) {
                            this->clip_colours_565[lane] = colour;
                            this->clip_colours_bright[lane] = clip_palette_colour(colour, 100);
                            this->clip_colours_dim[lane] = clip_palette_colour(colour, clip_dim_percent);
                            this->clip_colours_known[lane] = true;
                        }
                        const uint8_t bright = this->clip_colours_bright[lane];
                        for (uint8_t pad_row = 0; pad_row < clip_pad_rows; ++pad_row) {
                            const ClipPadState state = session_clips.state(lane, offset + pad_row);
                            const uint16_t drawn = (static_cast<uint16_t>(state) << 8) | bright;
                            if (this->drawn_clip_pads[pad_row][lane] == drawn)
                                continue;
                            this->draw_clip_pad(clip_pad_note(pad_row, lane), state, bright, this->clip_colours_dim[lane]);
                            this->drawn_clip_pads[pad_row][lane] = drawn;
                        }
                    }
                }
            #endif

            // Activator N mutes lane N; Solo N solos it (the rules for holding several are in
            // session/solo_buttons.h); with Shift, at the next bar (docs/session-mute.md).
            // Incoming channels are 1-based.
            void handle_mute_solo(uint8_t channel, uint8_t note, bool pressed) {
                if (
                    channel < 1
                    || channel > SessionLanes::lane_count
                )
                    return;
                const uint8_t lane = channel - 1;
                if (note == APC40MKII::tracks::BUTTON_SOLO) {
                    if (pressed)
                        session_mutes.press_solo(lane, this->apc40mkii_shift_held);
                    else
                        session_mutes.release_solo(lane);
                }
                else if (
                    note == APC40MKII::tracks::BUTTON_ACTIVATOR
                    && pressed
                )
                    session_mutes.press_mute(lane, this->apc40mkii_shift_held);
                else
                    return;
                this->lane_buttons_due = true;
            }

            // Record Arm N locks lane N (keeps its variation); holding it, or Shift + Record Arm, freezes it.
            // The rules are in session/lock_button.h; the hold and release come from the library's long
            // presses (see setup_long_presses()).
            // The library's ids use 0-based MIDI channels, so the channel is the lane.
            static bool record_arm_lane(APC40ControlId id, uint8_t &lane) {
                if (
                    id.kind != APC40ControlKind::Button
                    || id.index != APC40MKII::tracks::BUTTON_RECORD
                    || id.bank >= SessionLanes::lane_count
                )
                    return false;
                lane = id.bank;
                return true;
            }

            void handle_record_arm(uint8_t channel, uint8_t note, bool pressed) {
                if (
                    note != APC40MKII::tracks::BUTTON_RECORD
                    || channel < 1
                    || channel > SessionLanes::lane_count
                    || !pressed
                )
                    return;
                session_lanes.lock_button_pressed(channel - 1, this->apc40mkii_shift_held);
                this->lane_buttons_due = true;
            }

            bool record_arm_held(APC40ControlId id) {
                uint8_t lane;
                if (!record_arm_lane(id, lane))
                    return false;
                session_lanes.lock_button_held(lane);
                this->lane_buttons_due = true;
                return true;
            }

            bool record_arm_released(APC40ControlId id, bool was_held) {
                uint8_t lane;
                if (!record_arm_lane(id, lane))
                    return false;
                session_lanes.lock_button_released(lane, was_held);
                this->lane_buttons_due = true;
                return true;
            }

            // The buttons with long presses, from the library's hold and release timing: Record Arm (hold =
            // freeze), Scene Launch (hold = at the end of the 2-phrase cycle) and the clip pads (hold = at the
            // next phrase). Each handler says whether the button was its own.
            void setup_long_presses() {
                this->apc_controller.setMillisProvider([] { return millis(); });
                this->apc_controller.setLongPressMs(long_press_ms);
                this->apc_controller.onButtonHeld = [this](APC40ControlId id) {
                    #ifdef ENABLE_PROGRESSION
                        if (this->scene_launch_held(id))
                            return;
                    #endif
                    #ifdef APC40_SESSION_CLIPS
                        if (this->clip_pad_held(id))
                            return;
                    #endif
                    this->record_arm_held(id);
                };
                this->apc_controller.onButtonReleased = [this](APC40ControlId id, bool was_held) {
                    #ifdef ENABLE_PROGRESSION
                        if (this->scene_launch_released(id, was_held))
                            return;
                    #endif
                    #ifdef APC40_SESSION_CLIPS
                        if (this->clip_pad_released(id, was_held))
                            return;
                    #endif
                    this->record_arm_released(id, was_held);
                };
            }
        #endif

        APC40CueKnobParameterInput *cue_knob_input = nullptr;
        APC40LogicalKnobParameterInput *track_knob_inputs[APC40MKII::tracks::NUM_BANKS][APC40MKII::tracks::NUM_KNOBS] = {};
        #ifdef ENABLE_APC40_DEVICE_KNOBS
            APC40LogicalKnobParameterInput *device_knob_inputs[APC40MKII::device::NUM_BANKS][APC40MKII::device::NUM_KNOBS] = {};
        #endif
        APC40TempoKnobWrapper *tempo_knob_input = nullptr;
        APC40ParameterInputMap apc_control_inputs;

        MIDICCParameterInput *track_fader_inputs[APC40MKII::tracks::NUM_FADERS] = {};
        MIDICCParameterInput *master_fader_input = nullptr;
        MIDICCParameterInput *crossfader_input = nullptr;

        #ifdef ENABLE_APC40_DEVICE_KNOBS
            void initialize_device_knob_inputs() {
                for (uint8_t bank = 0; bank < APC40MKII::device::NUM_BANKS; ++bank) {
                    for (uint8_t knob = 0; knob < APC40MKII::device::NUM_KNOBS; ++knob) {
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

        #ifdef ENABLE_APC40_LANE_KNOBS
            DirectControlFeedback device_knob_feedback{"APC40"};

            // device bank N shows knob page N of the selected lane's behaviour (session/lane_knobs.h)
            static bool get_lane_knob(uint8_t bank, uint8_t knob, LaneKnob &out) {
                if (knob >= LaneKnobPage::knob_count) return false;

                LaneKnobPage page;
                if (!session_lanes.get_knob_page(session_lanes.selected(), bank, page)) return false;

                out = page.knobs[knob];
                return out.valid();
            }

            // knob positions <-> values (with detents) are worked out by LaneKnob::mapping(), session/knob_mapping.h
            void handle_device_knob(uint8_t bank, uint8_t knob, uint8_t value) {
                // the selected lane's own page: just after a lane change, the controller's bank may not
                // have caught up yet (loop() brings it into line)
                (void)bank;
                LaneKnob target;

                if (!get_lane_knob(session_lanes.knob_page(), knob, target)) return;

                const double new_value = target.mapping().value_for_knob(value);
                if (!target.control->set(*target.host, new_value)) return;

                // e.g. "Kick: Steps 12 (frozen)" when the turn is kept but not heard yet; centred knobs
                // get a centred value bar, matching their ring
                DirectControlChangeStyle style;
                style.note = SessionLanes::knob_held_reason(session_lanes.lane_lock(session_lanes.selected()), target);
                style.centred = target.centred;
                // e.g. a pattern's knobs flash in that pattern's colour; otherwise the lane's
                style.has_colour = target.has_colour;
                style.colour = target.colour;

                this->device_knob_feedback.report_change(*target.host, *target.control, style);
            }

            // Rings of the visible page follow the values (whoever changed them); knobs with nothing
            // mapped go dark. A ring only moves when its position no longer maps to the value, so
            // turning isn't fought. Knobs whose turns aren't heard right now (frozen lane, master x0)
            // show a single dot instead of a bar.
            void update_device_knob_rings() {
                LaneKnobPage page;
                const uint8_t lane = session_lanes.selected();
                const uint8_t bank = session_lanes.knob_page();
                const bool has_page = session_lanes.get_knob_page(lane, bank, page);
                const LaneLock lock = session_lanes.lane_lock(lane);

                for (uint8_t knob = 0; knob < LaneKnobPage::knob_count; ++knob) {
                    const APC40ControlId id {APC40ControlKind::DeviceKnob, bank, knob};
                    APC40VirtualEncoderState state;

                    if (!this->apc_controller.getKnobState(id, state))
                        continue;

                    if (!has_page || !page.knobs[knob].valid()) {
                        if (state.ringMode == APC40EncoderRingMode::Off)
                            // already set, skip
                            continue;
                        state.ringMode = APC40EncoderRingMode::Off;
                        this->apc_controller.setKnobState(id, state);
                        continue;
                    }

                    const DirectControl &control = *page.knobs[knob].control;
                    const DirectControlHost &host = *page.knobs[knob].host;
                    const double value = control.get(host);
                    const KnobMapping mapping = page.knobs[knob].mapping();
                    const long value_key = mapping.key_for_value(value);
                    const uint8_t ring = mapping.knob_for_key(value_key);

                    // centred knobs (e.g. master density) light from the middle, so "normal" is visible
                    APC40EncoderPolarity polarity = APC40EncoderPolarity::Unipolar;
                    if (page.knobs[knob].centred)
                        polarity = APC40EncoderPolarity::Bipolar;

                    APC40EncoderRingMode ring_mode = APC40EncoderRingMode::Automatic;
                    
                    // if the knob is being held for a lock reason, force single ring mode
                    if (SessionLanes::knob_held_reason(lock, page.knobs[knob]) != nullptr)
                        ring_mode = APC40EncoderRingMode::Single;

                    // leave the ring alone while the knob's own position still lands on the value's step
                    // (or detent): pushing it to the "proper" position would fight slow turns
                    if (
                        state.ringMode == ring_mode
                        && state.polarity == polarity
                        && (state.value == ring || mapping.key_for_knob(state.value) == value_key)
                    )
                        continue;

                    state.value = ring;
                    state.polarity = polarity;
                    state.ringMode = ring_mode;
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
                for (uint8_t row = 0; row < APC40MKII::scene::NUM_SCENE_ROWS; ++row) {
                    for (uint8_t track = 0; track < APC40MKII::NUM_TRACKS; ++track) {
                        char name[17];
                        snprintf(name, sizeof(name), "Clip %u.%u",
                            static_cast<unsigned>(row + 1), static_cast<unsigned>(track + 1));
                        // pad notes count up from the bottom row
                        const uint8_t note = static_cast<uint8_t>(
                            ((APC40MKII::scene::NUM_SCENE_ROWS - 1) - row) * APC40MKII::NUM_TRACKS + track
                        );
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
                for (uint8_t track = 0; track < APC40MKII::NUM_TRACKS; ++track) {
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

                        snprintf(
                            name, sizeof(name), 
                            "Button %u",
                            static_cast<unsigned>(general_button_notes[index])
                        );

                        this->add_note_parameter_input(
                            {APC40ControlKind::Button, 0, general_button_notes[index]},
                            name, "APC40 Buttons"
                        );
                    }
                #endif
            }

            void update_note_parameter_inputs(uint8_t channel, uint8_t note, APC40InputPhase phase) {
                if (channel < 1 || channel > 16) return;

                const uint8_t zero_based_channel = channel - 1;

                for (APC40ControlKind kind : {APC40ControlKind::Button, APC40ControlKind::Pad}) {
                    auto *input = static_cast<APC40NoteParameterInput *>(
                        this->apc_control_inputs.resolve(
                            {kind, zero_based_channel, note}
                        )
                    );

                    if (input != nullptr) input->apply(phase);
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

        #if defined(ENABLE_APC40_PROBE) && defined(ENABLE_PROGRESSION)
            void print_scene_buttons();     // `apc scene`
        #endif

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
                this->sendRealTime(enabled ? midi_start : midi_stop);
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
            if (bank_index < APC40MKII::tracks::NUM_BANKS && track < APC40MKII::tracks::NUM_KNOBS)
                return this->track_knob_inputs[bank_index][track];
            return nullptr;
        }

        APC40LogicalKnobParameterInput *get_device_knob_input(uint8_t bank, uint8_t knob) const {
            #ifdef ENABLE_APC40_DEVICE_KNOBS
                if (bank < APC40MKII::device::NUM_BANKS && knob < APC40MKII::device::NUM_KNOBS)
                    return this->device_knob_inputs[bank][knob];
            #else
                (void)bank;
                (void)knob;
            #endif
            return nullptr;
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

            for (uint8_t bank = 0; bank < APC40MKII::tracks::NUM_BANKS; ++bank) {
                for (uint8_t track = 0; track < APC40MKII::tracks::NUM_KNOBS; ++track) {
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

            for (uint8_t track = 0; track < APC40MKII::tracks::NUM_FADERS; ++track) {
                this->track_fader_inputs[track] = this->addCCParameterInput(
                    APC40Controller::getTrackFaderName(track),
                    "APC40 Faders",
                    (byte)APC40MKII::tracks::CC_FADER,
                    (byte)(APC40MKII::CHAN_TRACK_1 + track)    // each fader is on its track's channel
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
            // the SESSION button: while MIDI Learn is on, toggles whether the APC40 takes part in it;
            // otherwise steps the menu through the selected lane's pages for the current knob bank
            // (Shift + SESSION: straight back to where the menu was)
            this->apc_controller.onSessionPressed = [this] {
                bool learning = false;
                #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                    this->synchronize_midi_learn_state();
                    learning = parameter_manager->is_midi_learn_active();
                    if (learning)
                        this->apc_controller.setMIDILearnDeviceState(!this->apc_controller.midiLearnDeviceState);
                #endif
                #ifdef ENABLE_SESSION
                    if (!learning) {
                        if (this->apc40mkii_shift_held)
                            session_lanes.request_menu_page_back();
                        else
                            session_lanes.request_menu_page_next();
                    }
                #endif
                (void)learning;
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
            #ifdef ENABLE_SESSION
                this->setup_long_presses();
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
            #ifdef ENABLE_APC40_LANE_KNOBS
                this->apc_controller.onDeviceKnobChanged = [this](uint8_t bank, uint8_t knob, uint8_t value) {
                    this->handle_device_knob(bank, knob, value);
                };
                // the device bank buttons choose the knob page; session_loop() shows what the knobs now do
                this->apc_controller.onDeviceBankSelected = [](uint8_t bank) {
                    session_lanes.select_knob_page(bank);
                };
            #endif

            this->apc_controller.onTrackFaderChanged = [this](uint8_t track, uint8_t value) {
                if (track < APC40MKII::tracks::NUM_FADERS && this->track_fader_inputs[track] != nullptr) {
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
                this->update_lane_button_leds(true);
            #endif
            #ifdef APC40_SESSION_CLIPS
                this->update_clip_leds(true);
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
                #ifdef ENABLE_SCREEN
                    // Bank Select is pressed in a callback; the flash is shown from here
                    if (this->scene_offset != this->scene_flashed_offset) {
                        this->scene_flashed_offset = this->scene_offset;
                        this->flash_scene_viewport();
                    }
                #endif
            #endif

            #ifdef ENABLE_SESSION
                this->update_lane_button_leds();
            #endif

            #ifdef APC40_SESSION_CLIPS
                this->update_clip_leds();
            #endif

            this->synchronize_transport_state();
            
            #ifdef ENABLE_PARAMETERS_MIDI_LEARN
                this->synchronize_midi_learn_state();
            #endif

            #ifdef ENABLE_APC40_LANE_KNOBS
                // each lane remembers its own bank: on reselecting one, light that Bank button and have
                // the knobs use it
                if (this->apc_controller.getDeviceBank() != session_lanes.knob_page())
                    this->apc_controller.setDeviceBank(session_lanes.knob_page());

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
                this->lane_buttons_drawn = false;
                session_mutes.forget_solo_buttons();
            #endif
            #ifdef APC40_SESSION_CLIPS
                this->clip_leds_drawn = false;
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
                this->handle_mute_solo(inChannel, inNumber, inVelocity != 0);
            #endif
            #ifdef APC40_SESSION_CLIPS
                this->handle_clip_pad(inChannel, inNumber, inVelocity != 0);
                this->handle_clip_stop(inChannel, inNumber, inVelocity != 0);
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
            #ifdef ENABLE_SESSION
                this->handle_mute_solo(inChannel, inNumber, false);
            #endif
            #ifdef APC40_SESSION_CLIPS
                this->handle_clip_stop(inChannel, inNumber, false);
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