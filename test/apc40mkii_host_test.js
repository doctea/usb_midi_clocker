const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawnSync } = require('child_process');

const root = path.resolve(__dirname, '..');
const libraries = path.resolve(root, '../my_libraries');
const apcLibrary = process.env.APC40MKII_DIR || path.join(libraries, 'apc40mkii');
const parameters = process.env.PARAMETERS_DIR || path.join(libraries, 'parameters');
const foundling = process.env.FOUNDLING_DIR || path.join(libraries, 'foundling');
function withoutIncludes(filename) {
    return fs.readFileSync(filename, 'utf8').replace(/^\s*#(?:include .*|pragma once)\r?$/gm, '');
}
const parameterInput = withoutIncludes(path.join(parameters, 'include/parameter_inputs/ParameterInput.h'));
const midiInput = withoutIncludes(path.join(parameters, 'include/parameter_inputs/MIDIParameterInput.h'));
const midiSource = withoutIncludes(path.join(parameters, 'include/midi/midi_cc_source.h'));
const learnMethods = fs.readFileSync(path.join(parameters, 'include/ParameterManager.h'), 'utf8')
    .match(/^\s*#ifdef ENABLE_PARAMETERS_MIDI_LEARN\r?\n([\s\S]*?)^\s*#endif/m)[1];
const learnControl = fs.readFileSync(path.join(parameters, 'include/mymenu_items/ParameterMenuItems.h'), 'utf8')
    .match(/class ParameterModSlotMidiLearnControl[\s\S]*?\n    };/)[0];
const modulationRow = fs.readFileSync(path.join(parameters, 'include/mymenu_items/ParameterMenuItems.h'), 'utf8')
    .match(/class ParameterModSlotRow :[\s\S]*?\n};/)[0];
const lifecycleOnly = process.argv.includes('--learn-lifecycle-only');
const learnBaseOnly = process.argv.includes('--learn-base');
const sceneOnly = process.argv.includes('--scene-only');
const sessionOnly = process.argv.includes('--session');
const learnEnabled = lifecycleOnly || learnBaseOnly || sessionOnly || process.argv.includes('--learn');
const featureProfiles = [
    ['--device-knobs', 'ENABLE_APC40_DEVICE_KNOBS'],
    ['--clip-pads', 'ENABLE_APC40_CLIP_PADS'],
    ['--track-buttons', 'ENABLE_APC40_TRACK_BUTTONS'],
    ['--general-buttons', 'ENABLE_APC40_GENERAL_BUTTONS']
].filter(([argument]) => process.argv.includes(argument));
if (featureProfiles.length > 1) throw new Error('Select only one APC40 feature profile at a time');
const extendedEnabled = process.argv.includes('--extended') ||
    (process.argv.includes('--learn') && !lifecycleOnly && !learnBaseOnly);
const apcInputs = withoutIncludes(path.join(apcLibrary, 'src/APC40ParameterInputs.h'));
const behaviour = withoutIncludes(path.join(root, 'include/behaviours/behaviour_apc40mkii.h'));
const transport = withoutIncludes(path.join(root, 'src/behaviours/behaviour_apc40mkii.cpp'));
const sessionSource = fs.readFileSync(path.join(root, 'src/session_controller.cpp'), 'utf8');
const setupSessionLearn = sessionSource.match(/static void setup_session_learn\(\) \{[\s\S]*?\n\}/)[0];
const captureRequest = sessionSource.match(/void request_session_capture\(bool overwrite\) \{[\s\S]*?\n\}/)[0];
const recallRequest = sessionSource.match(/void request_session_recall\(bool stop\) \{[\s\S]*?\n\}/)[0];
const sessionFocus = sessionSource.match(/void session_report_focus\([^]*?\n\}/)[0];
const source = `
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <vector>
#include "LinkedList.h"
#include "APC40Controller.h"
#include "transport_state.h"
#ifdef ENABLE_SESSION
    #include "session_controller.h"
#endif
using byte = uint8_t;
#define ENABLE_APC40MKII
#define ENABLE_PROGRESSION
#define APC40_ENABLE_PARAMETERS 1
#define FLASHMEM
#ifndef F
#define F(text) text
#endif
#ifndef Debug_printf
#define Debug_printf(...) ((void)0)
#endif
template<typename Value> Value constrain(Value value, Value low, Value high) {
    return std::max(low, std::min(value, high));
}
enum VALUE_TYPE { UNIPOLAR, BIPOLAR };
constexpr int NUM_SONG_SECTIONS = 10;
struct Arranger {
    int8_t current_section = 0;
    int8_t pending_phrase_section = -1;
    bool queue_phrase_section(int8_t section) { pending_phrase_section = section; return true; }
    void cancel_phrase_section() { pending_phrase_section = -1; }
} test_arranger;
Arranger *arranger = &test_arranger;
${parameterInput}
${midiInput}
struct FloatParameter {
    struct Connection {
        BaseParameterInput *parameter_input = nullptr;
        bool midi_learn_active = false;
        float amount = 0.37f;
    } connections[3];
    unsigned assignments = 0;
    bool is_valid_slot(int slot) const { return slot >= 0 && slot < 3; }
    bool move_slot(int from, int to) {
        if (!is_valid_slot(from) || !is_valid_slot(to)) return false;
        Connection saved = connections[from];
        const int direction = from < to ? 1 : -1;
        for (int slot = from; slot != to; slot += direction) connections[slot] = connections[slot + direction];
        connections[to] = saved;
        return true;
    }
    void set_slot_input(int slot, BaseParameterInput *input) {
        assert(is_valid_slot(slot));
        connections[slot].parameter_input = input;
        ++assignments;
    }
    void set_slot_0_input(BaseParameterInput *input) { set_slot_input(0, input); }
    void set_slot_1_input(BaseParameterInput *input) { set_slot_input(1, input); }
    void set_slot_2_input(BaseParameterInput *input) { set_slot_input(2, input); }
    BaseParameterInput *get_slot_0_input() { return connections[0].parameter_input; }
    BaseParameterInput *get_slot_1_input() { return connections[1].parameter_input; }
    BaseParameterInput *get_slot_2_input() { return connections[2].parameter_input; }
};
struct ParameterManager {
    std::vector<void *> inputs;
    std::vector<BaseParameterInput *> available;
    std::vector<BaseParameterInput *> *available_inputs = &available;
    template<typename Input> void addInput(Input *input) { inputs.push_back(input); }
    #ifdef ENABLE_PARAMETERS_MIDI_LEARN
        ${learnMethods}
    #endif
} manager;
ParameterManager *parameter_manager = &manager;
${midiSource}
#ifndef APC40_INPUT_FEATURES_CONFIGURED_EXTERNALLY
#define ENABLE_APC40_DEVICE_KNOBS
#endif
${apcInputs}
#ifndef APC40_HAS_NOTE_INPUTS
static_assert(sizeof(APC40ParameterInputMap) < 1024,
    "the APC control map without note inputs should stay compact");
#endif
struct DisplayMock {
    std::string text;
    void setTextSize(int) {}
    void print(const char *value) { text = value; }
    int getCursorY() { return 0; }
} display;
constexpr uint16_t C_WHITE = 0xffff;
constexpr uint16_t BLACK = 0;
constexpr int REDRAW_ON_CUSTOM = 1;
struct MenuItem {
    struct { bool go_back_on_select = false; } flags;
    uint16_t default_fg = C_WHITE;
    DisplayMock *tft = &display;
    explicit MenuItem(const char *) {}
    virtual ~MenuItem() = default;
    void colours(bool, uint16_t, uint16_t) {}
    void add_redraw_policy(int) {}
    virtual bool check_needs_redraw_custom(bool, bool) { return false; }
    virtual int renderValue(bool, bool, uint16_t) { return 0; }
    virtual bool action_opened() { return false; }
    virtual bool button_select() { return false; }
    virtual bool button_back() { return false; }
    virtual void on_hidden() {}
    virtual bool wants_fullscreen_overlay_when_opened_in_bar() { return false; }
};
struct ParameterSlotControlMixins {
    FloatParameter **parameter;
    uint8_t slot_number;
    ParameterSlotControlMixins(FloatParameter **value, uint8_t slot) : parameter(value), slot_number(slot) {}
    bool is_active() const {
        return parameter && *parameter && (*parameter)->is_valid_slot(slot_number) &&
            (*parameter)->connections[slot_number].midi_learn_active;
    }
    BaseParameterInput *get_slot_parameter_input() const {
        return parameter && *parameter && (*parameter)->is_valid_slot(slot_number)
            ? (*parameter)->connections[slot_number].parameter_input : nullptr;
    }
};
#ifdef ENABLE_PARAMETERS_MIDI_LEARN
${learnControl}
void test_learn_lifecycle() {
    FloatParameter first, second;
    MIDICCParameterInput input((char *)"Test", "Test", 7, 1);
    assert(!manager.is_midi_learn_active());
    assert(!manager.propose_midi_learn(&input));
    assert(!manager.start_midi_learn(nullptr, 0));
    assert(!manager.start_midi_learn(&first, 3));
    assert(!manager.start_midi_learn(&first, 255));
    assert(manager.start_midi_learn(&first, 1));
    const auto revision = manager.get_midi_learn_revision();
    assert(manager.start_midi_learn(&first, 1));
    assert(manager.get_midi_learn_revision() == revision);
    assert(!manager.start_midi_learn(nullptr, 0) && first.connections[1].midi_learn_active);
    assert(manager.start_midi_learn(&second, 2));
    assert(!first.connections[1].midi_learn_active && second.connections[2].midi_learn_active);
    manager.stop_midi_learn(&first, 1);
    assert(manager.is_midi_learn_active());
    assert(!manager.propose_midi_learn(nullptr));
    assert(manager.propose_midi_learn(&input));
    assert(second.connections[2].parameter_input == &input && second.assignments == 1);
    assert(second.connections[2].amount == 0.37f && !second.connections[2].midi_learn_active);
    assert(!manager.is_midi_learn_active() && !manager.propose_midi_learn(&input));
    FloatParameter *target = &first;
    ParameterModSlotMidiLearnControl control("Learn", &target, 0);
    assert(!control.wants_fullscreen_overlay_when_opened_in_bar());
    control.renderValue(false, false, 20);
    assert(display.text == "L");
    assert(control.action_opened() && manager.is_midi_learn_active());
    assert(control.check_needs_redraw_custom(false, false));
    control.renderValue(false, false, 20);
    assert(display.text == "?" && !control.check_needs_redraw_custom(false, false));
    assert(control.button_select() && !manager.is_midi_learn_active());
    assert(control.check_needs_redraw_custom(false, false));
    assert(control.action_opened() && !control.button_back() && !manager.is_midi_learn_active());
    assert(control.action_opened());
    target = nullptr;
    control.on_hidden();
    assert(!control.action_opened() && !manager.is_midi_learn_active());
    target = &first;
    ParameterModSlotMidiLearnControl invalid("Learn", &target, 3);
    invalid.renderValue(false, false, 20);
    assert(!invalid.action_opened() && !manager.is_midi_learn_active());
}
#endif
struct SubMenuItemBarCustomProportions : MenuItem {
    std::vector<float> proportions;
    std::vector<MenuItem *> items;
    int currently_selected = -1;
    int currently_opened = -1;
    SubMenuItemBarCustomProportions(const char *label, int columns, bool, bool)
        : MenuItem(label), proportions(columns) {}
    void set_column_proportion(unsigned column, float proportion) { proportions.at(column) = proportion; }
    void add(MenuItem *item) { items.push_back(item); }
    virtual int small_display(int, int, int, int, bool, bool, bool) { return 0; }
};
struct RowControlMock : MenuItem {
    template<typename... Args> RowControlMock(const char *label, Args...) : MenuItem(label) {}
};
struct ParameterModSlotRow;
struct ParameterSlotReorderControl : RowControlMock {
    explicit ParameterSlotReorderControl(ParameterModSlotRow *row) : RowControlMock("Move", row) {}
};
struct MenuMock {
    bool allow_transfer = true;
    bool transfer_opened_item(MenuItem *, MenuItem *) { return allow_transfer; }
} menuMock;
MenuMock *menu = &menuMock;
template<typename Parameter> using ParameterInputSelectorControl = RowControlMock;
using ParameterSlotInputSelectorControl = RowControlMock;
using ParameterMapPercentageControl = RowControlMock;
using ParameterConnectionPolarityTypeSelectorControl = RowControlMock;
using ParameterModSlotSHControl = RowControlMock;
using ParameterOperationModeControl = RowControlMock;
#ifndef APC40_TEST_SCENE_ONLY
${modulationRow}
void test_modulation_row_layout() {
    FloatParameter parameter;
    FloatParameter *target = &parameter;
    ParameterModSlotRow row("Slot", &target, 0);
    #ifdef ENABLE_PARAMETERS_MIDI_LEARN
        assert(row.items.size() == 7 && row.proportions.size() == 7);
        assert(dynamic_cast<ParameterModSlotMidiLearnControl *>(row.items[5]));
    #else
        assert(row.items.size() == 6 && row.proportions.size() == 6);
    #endif
    ParameterModSlotRow next("Next", &target, 1);
    row.link_next(&next);
    parameter.connections[0].amount = 0.25f;
    parameter.connections[1].amount = 0.75f;
    row.currently_selected = row.currently_opened = 0;
    menuMock.allow_transfer = false;
    assert(!row.move_grabbed_slot(&next) && parameter.connections[0].amount == 0.25f);
    menuMock.allow_transfer = true;
    assert(row.move_grabbed_slot(&next));
    assert(parameter.connections[0].amount == 0.75f && parameter.connections[1].amount == 0.25f);
    assert(row.currently_opened == -1 && next.currently_opened == 0 && next.currently_selected == 0);
    float total = 0;
    for (float proportion : row.proportions) {
        assert(proportion > 0);
        total += proportion;
    }
    assert(std::fabs(total - 1.0f) < 0.0001f);
}
#endif
#ifndef APC40_TEST_LIFECYCLE_ONLY
struct MIDIDeviceBase {
    std::vector<std::vector<uint8_t>> sent;
    void sendSysEx(std::size_t size, const uint8_t *data, bool) {
        sent.emplace_back(data, data + size);
    }
    void sendNoteOn(uint8_t note, uint8_t value, uint8_t channel) {
        sent.push_back({static_cast<uint8_t>(0x90 | (channel - 1)), note, value});
    }
    void sendNoteOff(uint8_t note, uint8_t value, uint8_t channel) {
        sent.push_back({static_cast<uint8_t>(0x80 | (channel - 1)), note, value});
    }
    void sendControlChange(uint8_t number, uint8_t value, uint8_t channel) {
        sent.push_back({static_cast<uint8_t>(0xB0 | (channel - 1)), number, value});
    }
    void setHandleControlChange(void (*)(uint8_t, uint8_t, uint8_t)) {}
    void setHandleNoteOn(void (*)(uint8_t, uint8_t, uint8_t)) {}
    void setHandleNoteOff(void (*)(uint8_t, uint8_t, uint8_t)) {}
};
struct DeviceBehaviourUSBBase {
    MIDIDeviceBase *device = nullptr;
    virtual ~DeviceBehaviourUSBBase() = default;
    virtual uint32_t get_packed_id() { return 0; }
    virtual const char *get_label() { return "USB"; }
    virtual void init() {}
    virtual void loop(uint32_t) {}
    virtual void setup_callbacks() {}
    virtual void disconnect_device() { device = nullptr; }
    virtual void receive_note_on(byte, byte, byte) {}
    virtual void receive_note_off(byte, byte, byte) {}
    virtual void receive_control_change(byte, byte, byte) {}
    bool is_connected() { return device != nullptr; }
};
#ifndef ENABLE_SESSION
struct SerialMock {
    explicit operator bool() const { return true; }
    template<typename... Args> void printf(const char *, Args...) {}
} Serial;
#else
SerialStub Serial;
const char* warning_label = "";
char linebuf[SL_MAX_LINE];
ISaveableSettingHost* SL_ROOT = nullptr;
SL_ArenaBase* sl_setting_arena = nullptr;
char sl_seg_pool[SL_SEG_POOL_SIZE], sl_label_pool[SL_LABEL_POOL_SIZE];
uint16_t sl_seg_pool_used = 0, sl_label_pool_used = 0;
SessionController session_controller;
${setupSessionLearn}
static const char* session_learn_message = "";
static std::string session_message;
static unsigned session_flash_count = 0;
void session_report_status(const char* message, bool, bool flash) {
    session_message = message;
    session_learn_message = session_message.c_str();
    if (flash) ++session_flash_count;
}
${sessionFocus}
#endif
static float bpm = 120.0f;
static uint32_t now = 0;
[[maybe_unused]] static uint32_t millis() { return now; }
static float get_bpm() { return bpm; }
static void set_bpm(float value) { bpm = value; }
TransportState transport_state;
static bool playing = false;
#ifdef ENABLE_SESSION
${captureRequest}
${recallRequest}
#endif
static unsigned stop_calls = 0;
static unsigned continue_calls = 0;
static uint32_t song_position = 384;
static void clock_stop() { ++stop_calls; playing = false; }
static void clock_continue() { ++continue_calls; playing = true; }
static unsigned session_page_requests = 0;
void request_session_page() { ++session_page_requests; }
#ifdef ENABLE_SESSION
static bool session_tab_selected = false;
bool session_page_selected() { return session_tab_selected; }
#endif
${behaviour}
${transport}
static bool close_to(float actual, float expected) {
    return std::fabs(actual - expected) < 0.0001f;
}
static bool sent_cc(const MIDIDeviceBase &device, uint8_t number, uint8_t value, uint8_t channel = 1) {
    const std::vector<uint8_t> expected = {static_cast<uint8_t>(0xB0 | (channel - 1)), number, value};
    return std::find(device.sent.begin(), device.sent.end(), expected) != device.sent.end();
}
static bool sent_led(const MIDIDeviceBase &device, uint8_t number, uint8_t channel, uint8_t value) {
    const uint8_t status = value == 0
        ? static_cast<uint8_t>(0x80 | channel)
        : static_cast<uint8_t>(0x90 | channel);
    const std::vector<uint8_t> expected = {status, number, value};
    return std::find(device.sent.begin(), device.sent.end(), expected) != device.sent.end();
}
static bool sent_button(const MIDIDeviceBase &device, uint8_t number, bool active) {
    const std::vector<uint8_t> expected = {
        static_cast<uint8_t>(active ? 0x90 : 0x80), number, static_cast<uint8_t>(active ? 3 : 0)
    };
    return std::find(device.sent.begin(), device.sent.end(), expected) != device.sent.end();
}
static MIDIParameterInputBase *find_input(DeviceBehaviour_APC40MKII &behaviour, const char *name) {
    for (auto *input : *behaviour.parameter_inputs)
        if (std::strcmp(input->get_name(), name) == 0) return input;
    assert(false);
    return nullptr;
}
class RawScanProbe : public MIDIParameterInputBase {
public:
    unsigned scans = 0;
    RawScanProbe() : MIDIParameterInputBase((char *)"Probe", "Test") {}
    bool responds_to_cc(byte, byte) override { ++scans; return false; }
};
#ifdef APC40_TEST_SESSION_ONLY
static void test_session_transport() {
    setup_session_learn();
    DeviceBehaviour_APC40MKII behaviour;
    MIDIDeviceBase device;
    behaviour.device = &device;
    behaviour.init();
    FloatParameter target;
    assert(manager.start_midi_learn(&target, 0));
    behaviour.loop(0);
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_RECORD, true));
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 127);
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 127);
    assert(session_page_requests == 1 && !manager.is_midi_learn_active());
    assert(target.assignments == 0 && !behaviour.get_record_enabled());
    behaviour.receive_note_off(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 0);
    assert(manager.start_midi_learn(&target, 0));
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_RECORD, 127);
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_RECORD, 127);
    assert(manager.is_midi_learn_active() && target.assignments == 0);
    device.sent.clear();
    now += 250;
    behaviour.loop(0);
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_RECORD, false));
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 127);
    behaviour.receive_control_change(1, APC40MKII::tracks::CC_KNOB_1, 71);
    assert(session_page_requests == 2 && !manager.is_midi_learn_active() && target.assignments == 0);
    behaviour.receive_note_off(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 0);
    behaviour.receive_note_off(1, APC40MKII::transport::NOTE_BUTTON_RECORD, 0);
    assert(manager.start_midi_learn(&target, 0));
    device.sent.clear();
    behaviour.loop(0);
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_RECORD, true));
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_RECORD, 127);
    behaviour.receive_control_change(1, APC40MKII::tracks::CC_KNOB_1, 72);
    assert(!manager.is_midi_learn_active());
    assert(target.connections[0].parameter_input == behaviour.get_track_knob_input(APC40TrackKnobBank::Pan, 0));
    assert(!behaviour.get_record_enabled());
    behaviour.receive_note_off(1, APC40MKII::transport::NOTE_BUTTON_RECORD, 0);
    assert(manager.start_midi_learn(&target, 1));
    behaviour.loop(0);
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_RECORD, 127);
    behaviour.receive_note_off(1, APC40MKII::transport::NOTE_BUTTON_RECORD, 0);
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_RECORD, 127);
    device.sent.clear();
    now += 250;
    behaviour.loop(0);
    behaviour.disconnect_device();
    behaviour.device = &device;
    behaviour.init();
    assert(session_page_requests == 2 && manager.is_midi_learn_active());
    behaviour.receive_control_change(1, APC40MKII::tracks::CC_KNOB_1, 90);
    assert(target.assignments == 1);
    SHStorage<2, 1> group, pattern;
    group.register_child(&pattern);
    assert(session_controller.add_target("test", "Test Behaviour", &group));
    assert(session_controller.add_target("test~pattern", "Test pattern", &pattern));
    assert(session_controller.assign(0, 1) == SessionController::Result::Ok);
    assert(!session_controller.queue_target_learn(nullptr) && manager.is_midi_learn_active());
    assert(session_controller.queue_target_learn(&group));
    assert(!manager.is_midi_learn_active() && !target.connections[1].midi_learn_active);
    const auto record = APC40MKII::transport::NOTE_BUTTON_RECORD;
    const auto select = APC40MKII::tracks::BUTTON_SELECTOR;
    behaviour.receive_note_on(8, select, 127);
    assert(!session_controller.lane_target(7));
    behaviour.receive_note_on(1, record, 127);
    behaviour.receive_note_on(1, record, 127);
    assert(session_controller.learn_armed() && !behaviour.get_record_enabled());
    assert(std::strcmp(session_learn_message, "Press Track Select") == 0);
    device.sent.clear();
    now += 250;
    behaviour.loop(0);
    assert(sent_button(device, record, false));
    behaviour.receive_note_on(8, select, 127);
    assert(!session_controller.lane_target(7));
    behaviour.receive_note_off(8, select, 0);
    behaviour.receive_note_on(8, select, 127);
    assert(session_controller.learn_armed() && !session_controller.lane_target(7));
    assert(std::strcmp(session_learn_message, "Target belongs to another lane") == 0);
    assert(session_controller.assign(0, SessionController::unassigned) == SessionController::Result::Ok);
    behaviour.receive_note_on(8, select, 127);
    assert(!session_controller.lane_target(7));
    behaviour.receive_note_on(8, select, 0);
    behaviour.receive_note_on(8, select, 127);
    assert(session_controller.lane_target(7)->host == &group && session_controller.selected_lane() == 7);
    assert(session_page_requests == 3 && !session_controller.learn_target() && !manager.is_midi_learn_active());
    assert(std::strcmp(session_learn_message, "Lane assigned") == 0);
    behaviour.receive_note_off(8, select, 0);
    behaviour.receive_note_off(1, record, 0);
    assert(session_controller.queue_target_learn(&group));
    behaviour.receive_note_on(1, record, 127);
    behaviour.receive_note_off(1, record, 0);
    behaviour.receive_note_on(1, record, 127);
    assert(!session_controller.learn_target());
    behaviour.receive_note_off(1, record, 0);
    assert(session_controller.queue_target_learn(&group));
    behaviour.receive_note_on(1, record, 127);
    assert(session_controller.learn_armed());
    assert(!manager.start_midi_learn(&target, 3) && session_controller.learn_armed());
    assert(manager.start_midi_learn(&target, 1) && !session_controller.learn_target());
    behaviour.receive_control_change(1, APC40MKII::tracks::CC_KNOB_1, 95);
    assert(target.assignments == 1);
    behaviour.receive_note_off(1, record, 0);
    behaviour.receive_note_on(1, record, 127);
    behaviour.receive_control_change(1, APC40MKII::tracks::CC_KNOB_1, 96);
    assert(target.assignments == 2 && !manager.is_midi_learn_active());
    behaviour.receive_note_off(1, record, 0);
    assert(session_controller.queue_target_learn(&group));
    behaviour.receive_note_on(1, record, 127);
    assert(session_controller.learn_armed());
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 127);
    behaviour.receive_note_on(2, select, 127);
    assert(session_page_requests == 4 && !session_controller.learn_target() && !session_controller.lane_target(1));
    behaviour.receive_note_off(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 0);
    behaviour.receive_note_off(2, select, 0);
    behaviour.receive_note_off(1, record, 0);
    assert(session_controller.queue_target_learn(&group));
    behaviour.receive_note_on(1, record, 127);
    assert(session_controller.learn_armed());
    behaviour.disconnect_device();
    assert(!session_controller.learn_target());
    behaviour.device = &device;
    behaviour.init();
    manager.stop_midi_learn();
    behaviour.receive_note_on(1, record, 127);
    assert(behaviour.get_record_enabled());
    assert(session_controller.focus(4, 0));
    const unsigned flashes_before_focus = session_flash_count;
    behaviour.receive_note_on(5, select, 127);
    assert(session_controller.selected_lane() == 0);
    assert(session_flash_count == flashes_before_focus);
    behaviour.receive_note_off(5, select, 0);
    session_tab_selected = true;
    assert(session_controller.quantize_mode() == SessionController::QuantizeMode::OneBar);
    const auto lane_select = APC40MKII::tracks::BUTTON_SELECTOR;
    behaviour.receive_note_on(1, lane_select, 127);
    assert(session_controller.selected_lane() == 0);
    device.sent.clear();
    behaviour.loop(0);
    assert(sent_led(device, lane_select, 0, 1));
    behaviour.receive_note_off(1, lane_select, 0);
    behaviour.receive_note_on(2, lane_select, 127);
    assert(session_controller.selected_lane() == 1);
    device.sent.clear();
    behaviour.loop(0);
    assert(sent_led(device, lane_select, 1, 1));
    behaviour.receive_note_off(2, lane_select, 0);
    behaviour.receive_note_on(1, lane_select, 127);
    assert(session_controller.selected_lane() == 0);
    behaviour.receive_note_off(1, lane_select, 0);
    for (uint8_t index = 0; index < 8; ++index) {
        const uint8_t note = APC40MKII::device::NOTE_BUTTON_1 + index;
        device.sent.clear();
        behaviour.receive_note_on(1, note, 127);
        assert(session_controller.quantize_mode() == static_cast<SessionController::QuantizeMode>(index));
        assert(std::strcmp(session_learn_message, SessionController::quantize_label(
            static_cast<SessionController::QuantizeMode>(index))) == 0);
        assert(sent_led(device, note, 1, 1));
        behaviour.receive_note_off(1, note, 0);
        behaviour.receive_note_on(1, note, 127);
        assert(session_controller.quantize_mode() == static_cast<SessionController::QuantizeMode>(index));
        behaviour.receive_note_off(1, note, 0);
    }
    device.sent.clear();
    behaviour.loop(0);
    assert(sent_led(device, APC40MKII::tracks::BUTTON_SELECTOR, 0, 1));
    assert(sent_led(device, APC40MKII::tracks::BUTTON_SOLO, 7, 0));
    const unsigned solo_flash_count = session_flash_count;
    behaviour.receive_note_on(8, APC40MKII::tracks::BUTTON_SOLO, 127);
    assert(session_controller.lane_mode(7) == SessionController::LaneMode::Solo);
    assert(sent_led(device, APC40MKII::tracks::BUTTON_SOLO, 7, 1));
    assert(session_flash_count == solo_flash_count + 1);
    behaviour.receive_note_on(8, APC40MKII::tracks::BUTTON_SOLO, 127);
    assert(session_flash_count == solo_flash_count + 1);
    behaviour.receive_note_off(8, APC40MKII::tracks::BUTTON_SOLO, 0);
    behaviour.receive_note_on(1, NOTE_BUTTON_SHIFT, 127);
    behaviour.receive_note_on(8, APC40MKII::tracks::BUTTON_SOLO, 127);
    assert(session_controller.lane_mode(7) == SessionController::LaneMode::Muted);
    assert(sent_led(device, APC40MKII::tracks::BUTTON_SOLO, 7, 2));
    behaviour.receive_note_off(8, APC40MKII::tracks::BUTTON_SOLO, 0);
    behaviour.receive_note_off(1, NOTE_BUTTON_SHIFT, 0);
    behaviour.receive_note_on(1, APC40MKII::tracks::BUTTON_ACTIVATOR, 127);
    assert(!session_controller.recall_pending());
    behaviour.receive_note_off(1, APC40MKII::tracks::BUTTON_ACTIVATOR, 0);
    behaviour.receive_note_on(1, APC40MKII::scene::BUTTON_CLIP_STOP, 127);
    assert(!session_controller.recall_pending());
    behaviour.receive_note_off(1, APC40MKII::scene::BUTTON_CLIP_STOP, 0);
    device.sent.clear();
    session_tab_selected = false;
    behaviour.receive_note_on(1, APC40MKII::scene::CLIP_LAUNCH_5_1, 127);
    assert(session_controller.recall_pending() == false);
    behaviour.receive_note_off(1, APC40MKII::scene::CLIP_LAUNCH_5_1, 0);
    session_tab_selected = true;
    const unsigned flashes_before_focus_after_quantize = session_flash_count;
    assert(manager.start_midi_learn(&target, 0));
    behaviour.receive_note_on(5, select, 127);
    assert(session_controller.selected_lane() == 0);
    assert(session_flash_count == flashes_before_focus_after_quantize);
    behaviour.receive_note_off(5, select, 0);
    manager.stop_midi_learn();
    behaviour.receive_note_on(5, select, 127);
    assert(session_controller.selected_scene() == 4 && session_controller.selected_lane() == 4);
    assert(session_flash_count == flashes_before_focus_after_quantize + 1);
    assert(session_message == "Lane 5\\nUnassigned");
    behaviour.receive_note_on(5, select, 127);
    assert(session_flash_count == flashes_before_focus_after_quantize + 1);
    behaviour.receive_note_off(5, select, 0);
    behaviour.receive_note_on(5, select, 127);
    behaviour.receive_note_off(5, select, 0);
    assert(session_flash_count == flashes_before_focus_after_quantize + 1);
    const auto top_right = APC40MKII::scene::CLIP_LAUNCH_1_8;
    const auto bottom_left = APC40MKII::scene::CLIP_LAUNCH_5_1;
    const auto bank_down = APC40MKII::device::NOTE_BUTTON_BANK_SELECT_DOWN;
    const auto bank_up = APC40MKII::device::NOTE_BUTTON_BANK_SELECT_UP;
    behaviour.receive_note_on(1, top_right, 127);
    assert(session_controller.selected_scene() == 0 && session_controller.selected_lane() == 7);
    assert(session_flash_count == flashes_before_focus_after_quantize + 2);
    assert(session_message == "Scene 1 / Lane 8\\nTest Behaviour");
    behaviour.receive_note_on(1, bank_down, 127);
    assert(session_controller.selected_scene() == 5 && session_controller.selected_lane() == 7);
    assert(session_flash_count == flashes_before_focus_after_quantize + 3);
    assert(session_message == "Scene 6 / Lane 8\\nTest Behaviour");
    behaviour.receive_note_on(1, bottom_left, 127);
    assert(session_controller.selected_scene() == 9 && session_controller.selected_lane() == 0);
    behaviour.receive_note_off(1, bottom_left, 0);
    behaviour.receive_note_on(1, top_right, 127);
    assert(session_controller.selected_scene() == 9);
    assert(session_flash_count == flashes_before_focus_after_quantize + 4);
    behaviour.receive_note_on(1, top_right, 0);
    behaviour.receive_note_on(1, top_right, 127);
    assert(session_controller.selected_scene() == 5 && session_controller.selected_lane() == 7);
    behaviour.receive_note_off(1, top_right, 0);
    behaviour.receive_note_off(1, bank_down, 0);
    behaviour.receive_note_on(1, bank_up, 127);
    behaviour.receive_note_off(1, bank_up, 0);
    assert(session_controller.selected_scene() == 0 && session_controller.selected_lane() == 7);
    const unsigned flashes_at_first_bank = session_flash_count;
    behaviour.receive_note_on(1, bank_up, 127);
    behaviour.receive_note_off(1, bank_up, 0);
    assert(session_flash_count == flashes_at_first_bank);
    assert(arranger->pending_phrase_section == -1 && !session_controller.capture_pending());
    assert(session_controller.accept_baseline());
    behaviour.receive_note_off(1, record, 0);
    playing = true;
    behaviour.receive_note_on(1, record, 127);
    assert(std::strcmp(session_learn_message, "Live capture queued") == 0);
    assert(session_controller.capture_pending());
    assert(session_flash_count == flashes_at_first_bank);
    behaviour.receive_note_off(1, record, 0);
    assert(session_controller.service_capture());
    assert(session_controller.last_result() == SessionController::Result::NoChanges);
    playing = false;
    behaviour.receive_note_on(1, record, 127);
    assert(session_controller.capture_pending() && behaviour.get_record_enabled());
    assert(session_controller.service_capture());
    assert(session_controller.last_result() == SessionController::Result::NoChanges);
    behaviour.receive_note_on(1, record, 127);
    assert(!session_controller.capture_pending());
    session_controller.reset_project();
}
#endif
int main() {
    #ifdef APC40_TEST_SESSION_ONLY
        test_session_transport();
        std::cout << "Session focus flashes, navigation, RECORD learn, hold, blink and reconnect checks passed\\n";
        return 0;
    #endif
    #ifndef APC40_TEST_SCENE_ONLY
    test_modulation_row_layout();
    #endif
    DeviceBehaviour_APC40MKII behaviour;
    unsigned expected_inputs = 35;
#ifdef ENABLE_APC40_DEVICE_KNOBS
    expected_inputs += 64;
#endif
#ifdef ENABLE_APC40_CLIP_PADS
    expected_inputs += 40;
#endif
#ifdef ENABLE_APC40_TRACK_BUTTONS
    expected_inputs += 48;
#endif
#ifdef ENABLE_APC40_GENERAL_BUTTONS
    expected_inputs += 30;
#endif
    assert(manager.inputs.size() == expected_inputs);
#ifndef APC40_HAS_NOTE_INPUTS
    APC40ParameterInputMap default_map;
    const APC40ControlId disabled_note{APC40ControlKind::Pad, 0, 0};
    assert(!default_map.bind(disabled_note, nullptr));
    assert(default_map.resolve(disabled_note) == nullptr);
#endif
    auto *pan = behaviour.get_track_knob_input(APC40TrackKnobBank::Pan, 0);
    auto *sends = behaviour.get_track_knob_input(APC40TrackKnobBank::Sends, 0);
    auto *user = behaviour.get_track_knob_input(APC40TrackKnobBank::User, 7);
    assert(pan && sends && user);
    assert(sends->get_bank() == APC40TrackKnobBank::Sends && sends->get_track() == 0);
    assert(user->get_track() == 7);
    assert(std::strcmp(pan->get_group_and_name(), "APC40 Pan:PanKnob1") == 0);
    assert(std::strcmp(sends->get_group_and_name(), "APC40 Sends:SendsKnob1") == 0);
    assert(std::strcmp(user->get_group_and_name(), "APC40 User:UserKnob8") == 0);
    assert(!behaviour.get_track_knob_input(APC40TrackKnobBank::Pan, 8));
    assert(!behaviour.get_track_knob_input(static_cast<APC40TrackKnobBank>(3), 0));
#ifdef ENABLE_APC40_DEVICE_KNOBS
    auto *device_knob = behaviour.get_device_knob_input(7, 7);
    assert(device_knob && device_knob == behaviour.get_device_knob_input(7, 7));
    assert(!behaviour.get_device_knob_input(8, 0) && !behaviour.get_device_knob_input(0, 8));
    assert(std::strcmp(device_knob->get_group_and_name(), "APC40 Device8:Device8Knob8") == 0);
    APC40ParameterInputMap device_map;
    assert(device_map.bind(device_knob->get_control_id(), device_knob));
    assert(device_map.resolve(device_knob->get_control_id()) == device_knob);
#else
    assert(behaviour.get_device_knob_input(0, 0) == nullptr);
#endif
#ifdef ENABLE_APC40_CLIP_PADS
    auto *pad_input = behaviour.get_note_input(
        {APC40ControlKind::Pad, 0, APC40MKII::scene::CLIP_LAUNCH_1_1});
    assert(pad_input);
    assert(pad_input->get_mode() == APC40NoteParameterInputMode::Momentary);
    assert(std::strcmp(pad_input->get_name(), "Clip 1.1") == 0);
#else
    assert(behaviour.get_note_input({APC40ControlKind::Pad, 0,
        APC40MKII::scene::CLIP_LAUNCH_1_1}) == nullptr);
#endif
#ifdef ENABLE_APC40_TRACK_BUTTONS
    auto *track_button_input = behaviour.get_note_input(
        {APC40ControlKind::Button, 0, APC40MKII::tracks::BUTTON_RECORD});
    assert(track_button_input);
    assert(std::strcmp(track_button_input->get_name(), "T1 Record") == 0);
#else
    assert(behaviour.get_note_input({APC40ControlKind::Button, 0,
        APC40MKII::tracks::BUTTON_RECORD}) == nullptr);
#endif
#ifdef ENABLE_APC40_GENERAL_BUTTONS
    auto *general_button_input = behaviour.get_note_input(
        {APC40ControlKind::Button, 0, APC40MKII::tempo::NOTE_BUTTON_METRONOME});
    assert(general_button_input);
#else
    assert(behaviour.get_note_input({APC40ControlKind::Button, 0,
        APC40MKII::tempo::NOTE_BUTTON_METRONOME}) == nullptr);
#endif
#if defined(ENABLE_APC40_CLIP_PADS) || defined(ENABLE_APC40_TRACK_BUTTONS)
    assert(behaviour.get_note_input({APC40ControlKind::TrackKnob, 0, 0}) == nullptr);
#endif
    assert(pan->supports_bipolar_input());
    assert(sends->set_value(37) && sends->get_value() == 37);
    assert(pan->get_value() == 0);
    assert(user->set_value(255) && user->get_value() == 127);
    behaviour.init();
    assert(!behaviour.get_record_enabled());
    playing = true;
    transport_state.record_enabled = true;
    MIDIDeviceBase device;
    behaviour.device = &device;
    behaviour.init();
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_PLAY, true));
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_RECORD, true));
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_SESSION, false));
    assert(sent_cc(device, APC40MKII::tracks::CC_KNOB_1 + 8, 2));
    behaviour.receive_note_on(2, APC40MKII::scene::SCENE_LAUNCH_ROW_1, 127);
    assert(arranger->pending_phrase_section == -1);
    behaviour.receive_note_on(1, APC40MKII::scene::SCENE_LAUNCH_ROW_1, 127);
    assert(arranger->pending_phrase_section == 0);
    behaviour.receive_note_on(1, APC40MKII::scene::SCENE_LAUNCH_ROW_1, 127);
    assert(arranger->pending_phrase_section == 0);
    behaviour.receive_note_off(1, APC40MKII::scene::SCENE_LAUNCH_ROW_1, 0);
    behaviour.receive_note_on(1, APC40MKII::scene::SCENE_LAUNCH_ROW_1, 127);
    assert(arranger->pending_phrase_section == -1);
    behaviour.receive_note_on(1, APC40MKII::scene::SCENE_LAUNCH_ROW_1, 0);
    behaviour.receive_note_on(1, APC40MKII::device::NOTE_BUTTON_BANK_SELECT_DOWN, 127);
    behaviour.receive_note_off(1, APC40MKII::device::NOTE_BUTTON_BANK_SELECT_DOWN, 0);
    behaviour.receive_note_on(1, APC40MKII::scene::SCENE_LAUNCH_ROW_5, 127);
    assert(arranger->pending_phrase_section == 9);
    behaviour.receive_note_off(1, APC40MKII::scene::SCENE_LAUNCH_ROW_5, 0);
    behaviour.receive_note_on(1, APC40MKII::device::NOTE_BUTTON_BANK_SELECT_UP, 127);
    behaviour.receive_note_off(1, APC40MKII::device::NOTE_BUTTON_BANK_SELECT_UP, 0);
    behaviour.receive_note_on(1, APC40MKII::scene::SCENE_LAUNCH_ROW_5, 127);
    assert(arranger->pending_phrase_section == 4);
    behaviour.receive_note_off(1, APC40MKII::scene::SCENE_LAUNCH_ROW_5, 0);
    arranger->cancel_phrase_section();
#ifdef ENABLE_APC40_DEVICE_KNOBS
    assert(device_knob->set_value(42));
    device.sent.clear();
    behaviour.receive_note_on(1, APC40MKII::device::NOTE_BUTTON_8, 127);
    assert(sent_cc(device, APC40MKII::device::CC_KNOB_8, 42));
    behaviour.receive_control_change(1, APC40MKII::device::CC_KNOB_8, 76);
    assert(device_knob->get_value() == 76 && close_to(device_knob->get_normal_value_unipolar(), 76.0f / 127.0f));
#endif
#ifdef ENABLE_APC40_CLIP_PADS
    behaviour.receive_note_on(1, APC40MKII::device::NOTE_BUTTON_1, 127);
    behaviour.receive_note_on(1, APC40MKII::scene::CLIP_LAUNCH_1_1, 127);
    assert(pad_input->is_active() && pad_input->get_normal_value_unipolar() == 1.0f);
    behaviour.receive_note_on(1, APC40MKII::scene::CLIP_LAUNCH_1_1, 127);
    assert(pad_input->is_active());
    behaviour.receive_note_off(1, APC40MKII::scene::CLIP_LAUNCH_1_1, 0);
    assert(!pad_input->is_active() && pad_input->get_normal_value_unipolar() == 0.0f);
    behaviour.receive_note_on(1, APC40MKII::scene::CLIP_LAUNCH_1_1, 127);
    behaviour.receive_note_on(1, APC40MKII::scene::CLIP_LAUNCH_1_1, 0);
    assert(!pad_input->is_active());
#endif
#ifdef ENABLE_APC40_TRACK_BUTTONS
    track_button_input->set_mode(APC40NoteParameterInputMode::Toggle);
    behaviour.receive_note_on(1, APC40MKII::tracks::BUTTON_RECORD, 127);
    assert(track_button_input->is_active());
    behaviour.receive_note_on(1, APC40MKII::tracks::BUTTON_RECORD, 127);
    assert(track_button_input->is_active());
    behaviour.receive_note_off(1, APC40MKII::tracks::BUTTON_RECORD, 0);
    assert(track_button_input->is_active());
    behaviour.receive_note_on(1, APC40MKII::tracks::BUTTON_RECORD, 127);
    assert(!track_button_input->is_active());
    behaviour.receive_note_off(1, APC40MKII::tracks::BUTTON_RECORD, 0);
    track_button_input->set_mode(APC40NoteParameterInputMode::Momentary);
    behaviour.receive_note_on(1, APC40MKII::tracks::BUTTON_RECORD, 127);
    assert(track_button_input->is_active());
    track_button_input->set_mode(APC40NoteParameterInputMode::Toggle);
    assert(track_button_input->is_active());
    behaviour.receive_note_off(1, APC40MKII::tracks::BUTTON_RECORD, 0);
    assert(track_button_input->is_active());
    behaviour.receive_note_on(1, APC40MKII::tracks::BUTTON_RECORD, 127);
    assert(!track_button_input->is_active());
    behaviour.receive_note_off(1, APC40MKII::tracks::BUTTON_RECORD, 0);
    track_button_input->set_mode(APC40NoteParameterInputMode::Momentary);
#endif
#ifdef ENABLE_APC40_GENERAL_BUTTONS
    behaviour.receive_note_on(1, APC40MKII::tempo::NOTE_BUTTON_METRONOME, 127);
    assert(general_button_input->is_active());
    behaviour.receive_note_off(1, APC40MKII::tempo::NOTE_BUTTON_METRONOME, 0);
    assert(!general_button_input->is_active());
#endif
    assert(stop_calls == 0 && continue_calls == 0);
    device.sent.clear();
    behaviour.loop(0);
    assert(!device.sent.empty());
    device.sent.clear();
    behaviour.loop(0);
    assert(device.sent.empty());
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_PLAY, 127);
    assert(!playing && stop_calls == 1 && song_position == 384);
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_PLAY, false));
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_PLAY, 127);
    assert(stop_calls == 1 && continue_calls == 0);
    behaviour.receive_note_off(1, APC40MKII::transport::NOTE_BUTTON_PLAY, 127);
    assert(stop_calls == 1 && continue_calls == 0);
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_PLAY, 127);
    assert(playing && continue_calls == 1 && song_position == 384);
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_PLAY, true));
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_RECORD, 127);
    assert(!behaviour.get_record_enabled());
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_RECORD, 127);
    assert(!behaviour.get_record_enabled());
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_RECORD, 0);
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_RECORD, 127);
    assert(behaviour.get_record_enabled());
    device.sent.clear();
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 127);
    assert(device.sent.empty());
    behaviour.receive_note_off(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 0);
    unsigned session_presses = 0;
    behaviour.on_session_pressed = [&] { ++session_presses; behaviour.set_session_state(true); };
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 127);
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 127);
    assert(session_presses == 1);
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_SESSION, true));
    device.sent.clear();
    playing = false;
    transport_state.record_enabled = false;
    behaviour.set_session_state(false);
    behaviour.loop(0);
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_PLAY, false));
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_RECORD, false));
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_SESSION, false));
    assert(stop_calls == 1 && continue_calls == 1 && session_presses == 1);
    device.sent.clear();
    behaviour.loop(0);
    assert(device.sent.empty());
    RawScanProbe probe;
    behaviour.addParameterInput(&probe);
    behaviour.init();
    assert(!device.sent.empty());
    device.sent.clear();
    assert(sends->set_value(42));
    assert(device.sent.empty());
    behaviour.receive_note_on(1, APC40MKII::tracks::NOTE_BUTTON_SENDS, 127);
    assert(sent_cc(device, APC40MKII::tracks::CC_KNOB_1, 42));
    device.sent.clear();
    behaviour.receive_control_change(1, APC40MKII::tracks::CC_KNOB_1, 99);
    assert(sends->get_value() == 99 && pan->get_value() == 0);
    assert(probe.scans == 0);
    assert(device.sent.empty());
    assert(sends->set_value(64));
    assert(sent_cc(device, APC40MKII::tracks::CC_KNOB_1, 64));
    assert(close_to(sends->get_normal_value_unipolar(), 64.0f / 127.0f));
    assert(close_to(sends->get_normal_value_bipolar(), 0.0f));
    device.sent.clear();
    sends->input_type = BIPOLAR;
    sends->loop();
    assert(sent_cc(device, APC40MKII::tracks::CC_KNOB_1 + 8, 3));
    assert(sent_cc(device, APC40MKII::tracks::CC_KNOB_1, 64));
    device.sent.clear();
    sends->loop();
    assert(device.sent.empty());
    sends->input_type = UNIPOLAR;
    sends->loop();
    assert(sent_cc(device, APC40MKII::tracks::CC_KNOB_1 + 8, 2));
    device.sent.clear();
    user->input_type = BIPOLAR;
    user->loop();
    assert(device.sent.empty());
    behaviour.receive_note_on(1, APC40MKII::tracks::NOTE_BUTTON_USER, 127);
    assert(sent_cc(device, APC40MKII::tracks::CC_KNOB_8 + 8, 3));
    assert(sent_cc(device, APC40MKII::tracks::CC_KNOB_8, 127));
    assert(user->set_value(0));
    assert(close_to(user->get_normal_value_bipolar(), -1.0f));
    assert(std::strstr(user->getOutputValue(), "-100"));
    assert(user->set_value(127));
    assert(close_to(user->get_normal_value_bipolar(), 1.0f));
    behaviour.receive_control_change(2, APC40MKII::tracks::CC_KNOB_8, 10);
    assert(user->get_value() == 127);
    assert(probe.scans == 1);
    probe.scans = 0;
    behaviour.receive_control_change(1, APC40MKII::tempo::CC_TEMPO, 1);
    assert(close_to(bpm, 121.0f));
    behaviour.receive_control_change(1, APC40MKII::tempo::CC_TEMPO, 127);
    assert(close_to(bpm, 120.0f) && probe.scans == 0);
    behaviour.receive_control_change(2, APC40MKII::tempo::CC_TEMPO, 1);
    assert(close_to(bpm, 120.0f) && probe.scans == 1);
    probe.scans = 0;
    auto *cue = find_input(behaviour, "CueKnob");
    assert(!cue->responds_to_cc(APC40MKII::tracks::CC_CUE_LEVEL, 1));
    behaviour.receive_control_change(1, APC40MKII::tracks::CC_CUE_LEVEL, 5);
    assert(close_to(cue->get_normal_value_unipolar(), 5.0f / 127.0f));
    behaviour.receive_control_change(1, APC40MKII::tracks::CC_CUE_LEVEL, 127);
    assert(close_to(cue->get_normal_value_unipolar(), 4.0f / 127.0f));
    behaviour.receive_control_change(1, APC40MKII::tracks::CC_CUE_LEVEL, 120);
    assert(close_to(cue->get_normal_value_unipolar(), 0.0f));
    for (unsigned turn = 0; turn < 3; ++turn)
        behaviour.receive_control_change(1, APC40MKII::tracks::CC_CUE_LEVEL, 63);
    assert(close_to(cue->get_normal_value_unipolar(), 1.0f));
    assert(probe.scans == 0);
    behaviour.receive_control_change(2, APC40MKII::tracks::CC_CUE_LEVEL, 127);
    assert(close_to(cue->get_normal_value_unipolar(), 1.0f));
    assert(probe.scans == 1);
    probe.scans = 0;
    behaviour.receive_control_change(1, APC40MKII::tracks::CC_FADER, 11);
    behaviour.receive_control_change(8, APC40MKII::tracks::CC_FADER, 88);
    assert(close_to(find_input(behaviour, "TrackFader1")->get_normal_value_unipolar(), 11.0f / 127.0f));
    assert(close_to(find_input(behaviour, "TrackFader8")->get_normal_value_unipolar(), 88.0f / 127.0f));
    assert(probe.scans == 0);
    behaviour.receive_control_change(9, APC40MKII::tracks::CC_FADER, 55);
    assert(probe.scans == 1);
    probe.scans = 0;
    behaviour.receive_control_change(1, APC40MKII::tracks::CC_FADER_MASTER, 70);
    behaviour.receive_control_change(1, APC40MKII::CC_CROSSFADER, 60);
    assert(close_to(find_input(behaviour, "MasterFader")->get_normal_value_unipolar(), 70.0f / 127.0f));
    assert(close_to(find_input(behaviour, "Crossfader")->get_normal_value_unipolar(), 60.0f / 127.0f));
    assert(probe.scans == 2);
    behaviour.receive_control_change(1, 100, 55);
    assert(probe.scans == 3);
    behaviour.disconnect_device();
    device.sent.clear();
    playing = true;
    behaviour.set_record_enabled(true);
    behaviour.set_session_state(true);
    behaviour.loop(0);
    assert(user->set_value(23));
    user->input_type = UNIPOLAR;
    user->loop();
    assert(device.sent.empty());
    behaviour.device = &device;
    behaviour.init();
    assert(playing && behaviour.get_record_enabled());
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_PLAY, true));
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_RECORD, true));
    assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_SESSION, true));
    assert(stop_calls == 1 && continue_calls == 1 && session_presses == 1);
    assert(user->get_value() == 23 && sends->get_value() == 64);
    assert(sent_cc(device, APC40MKII::tracks::CC_KNOB_8, 23));
    assert(sent_cc(device, APC40MKII::tracks::CC_KNOB_8 + 8, 2));
    device.sent.clear();
    assert(user->set_value(23));
    user->loop();
    assert(device.sent.empty());
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_PLAY, 127);
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_RECORD, 127);
    behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 127);
    assert(!playing && !behaviour.get_record_enabled());
    assert(stop_calls == 2 && continue_calls == 1 && session_presses == 2);
    #ifdef ENABLE_PARAMETERS_MIDI_LEARN
        test_learn_lifecycle();
        behaviour.on_session_pressed = nullptr;
        behaviour.set_session_state(false);
        FloatParameter target, other;
        const auto arm = [&] {
            behaviour.receive_note_off(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 0);
            behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 127);
        };
        behaviour.receive_note_off(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 0);
        behaviour.receive_note_on(1, APC40MKII::transport::NOTE_BUTTON_SESSION, 127);
        assert(manager.start_midi_learn(&target, 1));
        behaviour.receive_control_change(1, 48, 5);
        assert(manager.is_midi_learn_active() && target.assignments == 0);
        assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_SESSION, true));
        device.sent.clear();
        behaviour.loop(0);
        assert(device.sent.empty());
        arm();
        now += 250;
        behaviour.loop(0);
        assert(sent_button(device, APC40MKII::transport::NOTE_BUTTON_SESSION, false));
        behaviour.receive_control_change(2, 48, 7);
        behaviour.receive_control_change(1, 100, 7);
        assert(manager.is_midi_learn_active() && target.assignments == 0);
        behaviour.receive_control_change(1, 55, 71);
        assert(target.connections[1].parameter_input == user && target.assignments == 1);
        assert(user->get_value() == 71 && !manager.is_midi_learn_active());
        behaviour.receive_control_change(1, 55, 72);
        assert(target.assignments == 1 && user->get_value() == 72);
        FloatParameter scene_target;
        assert(manager.start_midi_learn(&scene_target, 0));
        arm();
        behaviour.receive_note_on(1, APC40MKII::scene::SCENE_LAUNCH_ROW_1, 127);
        behaviour.receive_note_off(1, APC40MKII::scene::SCENE_LAUNCH_ROW_1, 0);
        assert(arranger->pending_phrase_section == -1);
        manager.stop_midi_learn();
        assert(manager.start_midi_learn(&target, 0));
        arm();
        assert(manager.start_midi_learn(&other, 2));
        behaviour.receive_control_change(1, 55, 73);
        assert(manager.is_midi_learn_active() && other.assignments == 0);
        arm();
        manager.stop_midi_learn();
        assert(manager.start_midi_learn(&other, 2));
        behaviour.receive_control_change(1, 55, 74);
        assert(other.assignments == 0);
        arm();
        behaviour.disconnect_device();
        behaviour.device = &device;
        behaviour.init();
        behaviour.receive_control_change(1, 55, 75);
        assert(manager.is_midi_learn_active() && other.assignments == 0);
        arm();
        behaviour.receive_control_change(1, 55, 76);
        assert(other.connections[2].parameter_input == user && other.assignments == 1);
        for (uint8_t bank = 0; bank < 3; ++bank) {
            behaviour.receive_note_on(1, static_cast<uint8_t>(87 + bank), 127);
            for (uint8_t track = 0; track < 8; ++track) {
                assert(manager.start_midi_learn(&target, 0));
                arm();
                behaviour.receive_control_change(1, static_cast<uint8_t>(48 + track), 65);
                assert(!manager.is_midi_learn_active());
                assert(target.connections[0].parameter_input ==
                    behaviour.get_track_knob_input(static_cast<APC40TrackKnobBank>(bank), track));
            }
        }
        probe.scans = 0;
        for (uint8_t track = 0; track < 8; ++track) {
            assert(manager.start_midi_learn(&target, 0));
            arm();
            behaviour.receive_control_change(track + 1, 7, 90);
            char name[16];
            std::snprintf(name, sizeof(name), "TrackFader%u", track + 1);
            auto *input = find_input(behaviour, name);
            assert(!manager.is_midi_learn_active() && target.connections[0].parameter_input == input);
            assert(close_to(input->get_normal_value_unipolar(), 90.0f / 127.0f));
        }
        assert(probe.scans == 0);
        const uint8_t faders[] = {14, 15};
        const char *names[] = {"MasterFader", "Crossfader"};
        for (unsigned index = 0; index < 2; ++index) {
            assert(manager.start_midi_learn(&target, 0));
            arm();
            behaviour.receive_control_change(1, faders[index], 91);
            auto *input = find_input(behaviour, names[index]);
            assert(!manager.is_midi_learn_active() && target.connections[0].parameter_input == input);
            assert(close_to(input->get_normal_value_unipolar(), 91.0f / 127.0f));
        }
        assert(probe.scans == 2);
        assert(manager.start_midi_learn(&target, 0));
        arm();
        behaviour.receive_control_change(1, 47, 0);
        assert(manager.is_midi_learn_active());
        behaviour.receive_control_change(1, 47, 127);
        assert(!manager.is_midi_learn_active() && target.connections[0].parameter_input == cue);

    #ifdef ENABLE_APC40_EXTENDED_INPUTS
        for (uint8_t bank = 0; bank < 8; ++bank) {
            const uint8_t bank_note = static_cast<uint8_t>(APC40MKII::device::NOTE_BUTTON_1 + bank);
            behaviour.receive_note_on(1, bank_note, 127);
            behaviour.receive_note_off(1, bank_note, 0);
            for (uint8_t knob = 0; knob < 8; ++knob) {
                assert(manager.start_midi_learn(&target, 0));
                arm();
                behaviour.receive_control_change(1,
                    static_cast<uint8_t>(APC40MKII::device::CC_KNOB_1 + knob), 66);
                assert(!manager.is_midi_learn_active());
                assert(target.connections[0].parameter_input ==
                    behaviour.get_device_knob_input(bank, knob));
            }
        }

        assert(manager.start_midi_learn(&target, 0));
        arm();
        behaviour.receive_note_on(1, APC40MKII::scene::CLIP_LAUNCH_1_1, 127);
        assert(!manager.is_midi_learn_active() && target.connections[0].parameter_input == pad_input);
        assert(pad_input->is_active());
        behaviour.receive_note_off(1, APC40MKII::scene::CLIP_LAUNCH_1_1, 0);
        assert(!pad_input->is_active());

        assert(manager.start_midi_learn(&target, 0));
        arm();
        behaviour.receive_note_on(1, APC40MKII::tracks::BUTTON_RECORD, 127);
        assert(!manager.is_midi_learn_active() && target.connections[0].parameter_input == track_button_input);
        behaviour.receive_note_off(1, APC40MKII::tracks::BUTTON_RECORD, 0);
        assert(!track_button_input->is_active());
    #else
        const unsigned assignments_before_unmapped_note = target.assignments;
        assert(manager.start_midi_learn(&target, 0));
        arm();
        behaviour.receive_note_on(1, APC40MKII::scene::CLIP_LAUNCH_1_1, 127);
        assert(manager.is_midi_learn_active() &&
            target.assignments == assignments_before_unmapped_note);
        manager.stop_midi_learn();
    #endif

        APC40USBHostTransport map_transport;
        APC40Controller map_controller(map_transport);
        map_controller.setup_banks();
        APC40ParameterInputMap map;
        APC40LogicalKnobParameterInput mapped_device_knob((char *)"Device8Knob8", "APC40 Device8",
            map_controller, APC40ControlId{APC40ControlKind::DeviceKnob, 7, 7});
        assert(mapped_device_knob.set_value(42) && mapped_device_knob.get_value() == 42);
        mapped_device_knob.input_type = BIPOLAR;
        mapped_device_knob.loop();
        APC40VirtualEncoderState state;
        assert(map_controller.getKnobState(mapped_device_knob.get_control_id(), state));
        assert(state.value == 42 && state.polarity == APC40EncoderPolarity::Bipolar);
        assert(std::strcmp(mapped_device_knob.getInputInfo(), "Device 8 knob 8") == 0);
    #ifdef ENABLE_APC40_DEVICE_KNOBS
        assert(map.bind(mapped_device_knob.get_control_id(), &mapped_device_knob));
        assert(map.resolve(mapped_device_knob.get_control_id()) == &mapped_device_knob);
    #else
        assert(!map.bind(mapped_device_knob.get_control_id(), &mapped_device_knob));
        assert(map.resolve(mapped_device_knob.get_control_id()) == nullptr);
    #endif
        assert(map.bind({APC40ControlKind::TrackKnob, 0, 0}, pan));
        assert(map.resolve({APC40ControlKind::TrackKnob, 0, 0}) == pan);
        assert(map.resolve({APC40ControlKind::DeviceKnob, 0, 0}) == nullptr);
    #ifdef ENABLE_APC40_EXTENDED_INPUTS
        const APC40ControlId note_control{APC40ControlKind::Button, 3, 101};
        assert(map.bind_note(note_control, pad_input) && map.resolve(note_control) == pad_input);
        assert(!map.bind_note({APC40ControlKind::Button, 16, 101}, pad_input));
        assert(!map.bind({APC40ControlKind::DeviceKnob, 8, 0}, pan));
        assert(!map.bind({APC40ControlKind::TrackKnob, 3, 0}, pan));
        assert(!map.bind({APC40ControlKind::TrackFader, 0, 8}, pan));
        assert(!map.bind({APC40ControlKind::MasterFader, 1, 0}, pan));
        assert(!map.resolve({APC40ControlKind::Pad, 0, 0}));
        assert(!map_controller.getKnobState({APC40ControlKind::DeviceKnob, 8, 0}, state));
        assert(!map_controller.setKnobState({APC40ControlKind::TrackKnob, 0, 8}, state));
        assert(!map_controller.getKnobState({APC40ControlKind::TrackFader, 0, 0}, state));
    #ifdef ENABLE_APC40_DEVICE_KNOBS
        assert(map.bind(mapped_device_knob.get_control_id(), nullptr));
        assert(map.resolve(mapped_device_knob.get_control_id()) == nullptr);
    #endif
        APC40ParameterInputMap full_note_map;
        for (uint8_t channel = 0; channel < 16; ++channel) {
            for (uint8_t note = 0; note < 8; ++note) {
                assert(full_note_map.bind_note({APC40ControlKind::Button, channel, note}, pad_input));
            }
        }
        assert(full_note_map.resolve({APC40ControlKind::Button, 15, 7}) == pad_input);
        assert(!full_note_map.bind_note({APC40ControlKind::Pad, 0, 0}, pad_input));
        behaviour.receive_note_on(1, APC40MKII::scene::CLIP_LAUNCH_1_1, 127);
        assert(pad_input->is_active());
        behaviour.disconnect_device();
        assert(!pad_input->is_active());
    #endif
        std::cout << "MIDI learn bank identity, fader fallback, target changes and reconnect checks passed\\n";
    #endif
    std::cout << "APC40 MKII buttons, banked inputs, feedback, Cue, faders and reconnect checks passed\\n";
}
#else
int main() {
    #ifndef APC40_TEST_SCENE_ONLY
    test_modulation_row_layout();
    #endif
    test_learn_lifecycle();
    std::cout << "MIDI learn manager and menu lifecycle checks passed\\n";
}
#endif
`;
const temporary = fs.mkdtempSync(path.join(os.tmpdir(), 'apc40mkii-host-test-'));
try {
    const filename = path.join(temporary, 'test.cpp');
    const executable = path.join(temporary, process.platform === 'win32' ? 'test.exe' : 'test');
    fs.writeFileSync(filename, source);
    fs.writeFileSync(path.join(temporary, 'LinkedList.h'), `#pragma once
#include <vector>
template<typename Value> struct LinkedList : std::vector<Value> {
    void add(Value value) { this->push_back(value); }
    const Value& get(int index) const { return this->at(index); }
};
`);
    const implementation = ['APC40Controller.cpp', 'APC40Device.cpp', 'APC40Feedback.cpp', 'APC40BankSet.cpp', 'APCControl.cpp'];
    const compile = spawnSync(process.env.CXX || 'g++', [
        '-std=c++17', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-unknown-pragmas',
        ...(learnEnabled ? ['-DENABLE_PARAMETERS_MIDI_LEARN', '-DMENU_PERF_PARTIAL_UPDATES=1'] : []),
        ...(featureProfiles.length || learnBaseOnly ? ['-DAPC40_INPUT_FEATURES_CONFIGURED_EXTERNALLY'] : []),
        ...featureProfiles.map(([, macro]) => `-D${macro}`),
        ...(extendedEnabled ? ['-DENABLE_APC40_EXTENDED_INPUTS'] : []),
        ...(lifecycleOnly ? ['-DAPC40_TEST_LIFECYCLE_ONLY'] : []),
        ...(sceneOnly ? ['-DAPC40_TEST_SCENE_ONLY'] : []),
        ...(sessionOnly ? ['-DENABLE_SESSION', '-DAPC40_TEST_SESSION_ONLY'] : []),
        '-fsanitize=undefined', '-fno-sanitize-recover=undefined',
        '-I', temporary, '-I', path.join(apcLibrary, 'src'), '-I', path.join(foundling, 'include'),
        ...(sessionOnly ? ['-I', path.join(libraries, 'saveloadlib/test/native/stubs'),
            '-I', path.join(libraries, 'saveloadlib/include')] : []),
        '-I', path.join(root, 'include'),
        filename, ...implementation.map(name => path.join(apcLibrary, 'src', name)), '-o', executable
    ], { encoding: 'utf8' });
    if (compile.error) throw compile.error;
    if (compile.status !== 0) throw new Error(compile.stderr || compile.stdout);
    const run = spawnSync(executable, [], { encoding: 'utf8' });
    if (run.error) throw run.error;
    process.stdout.write(run.stdout);
    process.stderr.write(run.stderr);
    if (run.status !== 0) throw new Error(`Host test failed: ${run.status ?? run.signal}`);
} finally {
    fs.rmSync(temporary, { recursive: true, force: true });
}