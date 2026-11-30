const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawnSync } = require('child_process');

const root = path.resolve(__dirname, '..');
const libraries = path.resolve(root, '../my_libraries');
const temporary = fs.mkdtempSync(path.join(os.tmpdir(), 'session-host-'));
const menuImplementation = fs.readFileSync(path.join(root, 'src/mymenu/menu_session.cpp'), 'utf8')
    .replace(/^\s*#include .*\r?$/gm, '');
const sessionActions = fs.readFileSync(path.join(root, 'src/session_controller.cpp'), 'utf8')
    .match(/void request_session_capture\(bool overwrite\) \{[\s\S]*?(?=\nvoid service_session\()/)[0];
const loadedStateAction = fs.readFileSync(path.join(root, 'src/session_controller.cpp'), 'utf8')
    .match(/void session_accept_loaded_state\(\) \{[\s\S]*?\n\}/)[0];
const sessionNavigation = fs.readFileSync(path.join(root, 'src/session_controller.cpp'), 'utf8');
const sessionStatus = sessionNavigation.match(/void session_report_status\([^]*?\n\}/)[0];
const sessionFocus = sessionNavigation.match(/void session_report_focus\([^]*?\n\}/)[0];
const sessionPageRequest = sessionNavigation.match(/void request_session_page\(\) \{[\s\S]*?\n\}/)[0];
const sessionService = sessionNavigation.match(/void service_session\(\) \{[\s\S]*?\n\}/)[0];
const tickHandlerEntry = fs.readFileSync(path.join(root, 'src/main.cpp'), 'utf8')
    .match(/void do_tick\(uint32_t in_ticks\) \{[\s\S]*?(?=  static uint32_t last_processed_tick)/)[0];
const seqlibSettings = fs.readFileSync(path.join(libraries, 'seqlib/include/outputs/SeqlibSaveableSettings.h'), 'utf8');
const noteArraySetting = seqlibSettings.match(/class SaveableMIDINoteArraySetting[\s\S]*?\n};/)[0];
const outputSetting = seqlibSettings.match(/class LOutputSaveableSetting[\s\S]*?\n};/)[0];
const patternOutputMethods = fs.readFileSync(path.join(libraries, 'seqlib/src/sequencer/Base/Patterns.cpp'), 'utf8')
    .match(/BaseOutput\* BasePattern::find_output_by_name[\s\S]*?(?=\nvoid SimplePattern::trigger_on_for_step)/)[0];
const source = `
#include <cassert>
#include <vector>
#include "session_controller.h"
#include "saveload_settings.h"
SerialStub Serial;
const char* warning_label = "";
char linebuf[SL_MAX_LINE];
ISaveableSettingHost* SL_ROOT = nullptr;
SL_ArenaBase* sl_setting_arena = nullptr;
char sl_seg_pool[SL_SEG_POOL_SIZE], sl_label_pool[SL_LABEL_POOL_SIZE];
uint16_t sl_seg_pool_used = 0, sl_label_pool_used = 0;
static int allocations = 0;
static bool fail_allocations = false;
static void* counted_alloc(size_t size) {
    ++allocations;
    return fail_allocations ? nullptr : std::malloc(size);
}
struct Host : SHStorage<2, 3> {
    int value = 1, locked = 0, system = 0, notifications = 0;
    bool (*tick_check)() = nullptr;
    bool tick_observed = false;
    LSaveableSetting<int> setting{"value", "", &value, [this](int next) {
        value = next;
        if (tick_check) tick_observed = tick_check();
    }};
    VarSetting<int> lock_setting{"locked", "", &locked}, system_setting{"system", "", &system};
    void on_after_load() override { ++notifications; }
    Host() {
        register_setting(&setting, SL_SCOPE_SCENE);
        register_setting(&lock_setting, SL_SCOPE_SCENE);
        register_setting(&system_setting, SL_SCOPE_SYSTEM);
    }
};
static void lane_baseline_checks() {
    using Result = SessionController::Result;
    Host first, second;
    SessionController session(counted_alloc, std::free);
    assert(session.add_target("first", "First", &first));
    assert(session.add_target("second", "Second", &second));
    assert(!session.accept_lane_baseline(0) && session.last_result() == Result::Unavailable);
    assert(session.assign(0, 0) == Result::Ok && session.assign(1, 1) == Result::Ok);
    assert(session.accept_lane_baseline(0));
    assert(session.lane_baseline_ready(0) && !session.lane_baseline_ready(1));
    assert(session.request_capture(0, 1) == Result::Unavailable);
    first.value = 9;
    fail_allocations = true;
    assert(!session.accept_lane_baseline(0) && session.last_result() == Result::ResourceFailure);
    fail_allocations = false;
    assert(session.lane_baseline_ready(0));
    assert(session.request_capture(0, 0) == Result::Ok && session.service_capture());
    assert(std::strcmp(session.clip_line(0, 0, 0), "value=9") == 0);
    assert(session.accept_lane_baseline(1));
    session.invalidate_baseline();
    assert(!session.lane_baseline_ready(0) && !session.lane_baseline_ready(1));
    assert(session.accept_lane_baseline(0));
    fail_allocations = true;
    assert(!session.accept_baseline());
    fail_allocations = false;
    assert(!session.lane_baseline_ready(0) && !session.lane_baseline_ready(1));
    assert(session.request_capture(1, 0) == Result::Unavailable);
    assert(session.accept_lane_baseline(0));
    session.reset_project();
    assert(session.assign(0, 0) == Result::Ok && !session.lane_baseline_ready(0));
}
static void strict_apply_checks() {
    Host host;
    SL_ChangeSet changes(SL_SCOPE_SCENE, counted_alloc, std::free);
    assert(changes.stage_line("value=7") && changes.stage_line("locked=8junk"));
    assert(!changes.apply_strict(&host) && host.value == 1 && host.notifications == 0);
    changes.clear();
    assert(changes.stage_line("value=7") && changes.stage_line("missing=1"));
    assert(!changes.apply_strict(&host) && host.value == 1 && host.notifications == 0);
    changes.clear();
    assert(changes.stage_line("value=7") && changes.stage_line("locked=8"));
    host.lock_setting.recall_enabled = false;
    assert(!changes.apply_strict(&host) && host.value == 1 && host.notifications == 0);
    host.lock_setting.recall_enabled = true;
    fail_allocations = true;
    assert(!changes.apply_strict(&host) && host.value == 1 && host.notifications == 0);
    fail_allocations = false;
    assert(changes.apply_strict(&host) && host.value == 7 && host.locked == 8 && host.notifications == 1);
    assert(changes.apply_strict(&host) && host.notifications == 1);
}
struct midi_note_event_t { int8_t note, velocity, channel; };
${noteArraySetting}
static void packed_recall_checks() {
    SHStorage<0, 2> host;
    uint8_t locks[] = {0, 1};
    midi_note_event_t events[] = {{48, 100, 1}, {49, 101, 1}};
    SaveableByteArraySetting<uint8_t> lock_setting("locks", "", locks, 2);
    SaveableMIDINoteArraySetting event_setting("events", "", events, 2);
    host.register_setting(&lock_setting, SL_SCOPE_SNAPSHOT);
    host.register_setting(&event_setting, SL_SCOPE_SNAPSHOT);
    SL_ChangeSet changes(SL_SCOPE_SNAPSHOT);
    assert(changes.stage_line("locks=0100") && changes.stage_line("events=ff6401"));
    assert(!changes.apply_strict(&host) && locks[0] == 0 && events[0].note == 48);
    changes.clear();
    assert(changes.stage_line("locks=0100") && changes.stage_line("events=ff6401306502"));
    assert(changes.apply_strict(&host) && locks[0] == 1 && locks[1] == 0);
    assert(events[0].note == -1 && events[1].note == 48 && events[1].channel == 2);
}
struct BaseOutput {
    const char* label;
    bool matches_label(const char* name) const { return strcmp(label, name) == 0; }
};
struct BasePattern {
    BaseOutput* output = nullptr;
    std::vector<BaseOutput*>* available_outputs = nullptr;
    BaseOutput* find_output_by_name(const char*) const;
    void set_output_by_name(const char*);
    const char* get_output_label();
    void set_output(BaseOutput* selected) { output = selected; }
};
${outputSetting}
#define ENABLE_STORAGE
${patternOutputMethods}
static void output_recall_checks() {
    SHStorage<0, 1> host;
    BaseOutput kick{"Kick"};
    std::vector<BaseOutput*> outputs{&kick};
    BasePattern pattern;
    pattern.available_outputs = &outputs;
    LOutputSaveableSetting setting("output", "",
        [&pattern](const char* name) { pattern.set_output_by_name(name); },
        [&pattern] { return pattern.get_output_label(); },
        [&pattern](const char* value, SL_PreparedValue& prepared) -> bool {
            BaseOutput* selected = pattern.find_output_by_name(value);
            if (!selected && strcmp(value, "None") != 0) return false;
            return prepared.set(selected);
        },
        [&pattern](const SL_PreparedValue& prepared) {
            pattern.set_output(prepared.get<BaseOutput*>());
        });
    host.register_setting(&setting, SL_SCOPE_SCENE);
    SL_ChangeSet changes(SL_SCOPE_SCENE);
    assert(changes.stage_line("output=Kick") && changes.apply_strict(&host) && pattern.output == &kick);
    changes.clear();
    assert(changes.stage_line("output=Missing") && !changes.apply_strict(&host) && pattern.output == &kick);
    changes.clear();
    assert(changes.stage_line("output=None") && changes.apply_strict(&host) && pattern.output == nullptr);
}
int main() {
    lane_baseline_checks();
    strict_apply_checks();
    packed_recall_checks();
    output_recall_checks();
    Host group, first, second, output;
    SessionController session(counted_alloc, std::free);
    first.set_path_segment_fmt("%s", "pattern");
    output.set_path_segment_fmt("%s", "output");
    group.register_child(&first);
    group.register_child(&output);
    for (uint8_t lane = 0; lane < SessionController::lane_count; ++lane)
        assert(session.lane_target(lane) == nullptr);
    assert(session.add_target("group~first", "First", &first));
    assert(session.add_target("second", "Second", &second));
    assert(session.add_target("group", "Group", &group));
    assert(session.add_target("alias", "Alias", &first));
    assert(session.target_count() == 3);
    assert(!session.add_target("second", "Collision", &group));
    assert(session.assign(0, 0) == SessionController::Result::Ok);
    assert(session.assign(1, 0) == SessionController::Result::Overlap);
    assert(session.assign(1, 2) == SessionController::Result::Overlap);
    assert(session.assign(1, 1) == SessionController::Result::Ok);
    assert(session.assign(8, 0) == SessionController::Result::Invalid);
    assert(session.assign(2, 31) == SessionController::Result::Unavailable);
    const uint32_t revision = session.revision();
    assert(session.focus(9, 7) && session.revision() != revision);
    assert(!session.focus(10, 0) && session.selected_scene() == 9);
    assert(session.assign(0, SessionController::unassigned) == SessionController::Result::Ok);
    assert(session.assign(0, 2) == SessionController::Result::Ok);
    assert(session.assign(2, 0) == SessionController::Result::Overlap);
    assert(!session.arm_target_learn());
    assert(session.queue_target_learn(&group) && session.learn_target() == session.target(2));
    assert(session.learn_lane(2) == SessionController::Result::Unavailable);
    assert(session.arm_target_learn());
    assert(session.learn_lane(2) == SessionController::Result::Overlap && session.learn_armed());
    assert(session.learn_lane(0) == SessionController::Result::Ok);
    assert(session.selected_lane() == 0 && !session.learn_target() && !session.learn_armed());
    assert(session.queue_target_learn(&first) && session.arm_target_learn());
    session.reset_project();
    assert(!session.learn_target() && !session.learn_armed());
    assert(session.selected_lane() == 0 && session.selected_scene() == 0);
    assert(session.target_count() == 3 && session.lane_target(1) == nullptr);
    assert(session.accept_baseline());
    first.value = 12;
    assert(session.assign(0, 0) == SessionController::Result::Ok);
    assert(session.assign(1, 1) == SessionController::Result::Ok);
    const int before_request = allocations;
    assert(session.request_capture(2, 0) == SessionController::Result::Ok);
    assert(allocations == before_request);
    assert(session.request_capture(3, 0) == SessionController::Result::Busy);
    first.value = 18;
    first.locked = 1;
    first.system = 50;
    assert(session.service_capture());
    assert(session.last_result() == SessionController::Result::Ok);
    assert(session.cell(2, 0)->changes->size() == 1);
    assert(std::strcmp(session.clip_line(2, 0, 0), "value=18") == 0);
    assert(session.cell_available(2, 0) && !session.cell(3, 0)->changes);
    assert(session.request_capture(2, 0) == SessionController::Result::Occupied);
    first.value = 25;
    assert(session.request_capture(2, 0, true) == SessionController::Result::Ok);
    assert(session.service_capture());
    assert(std::strcmp(session.clip_line(2, 0, 0), "value=25") == 0);
    assert(session.undo_capture());
    assert(std::strcmp(session.clip_line(2, 0, 0), "value=18") == 0);
    assert(session.assign(0, SessionController::unassigned) == SessionController::Result::Ok);
    assert(!session.cell_available(2, 0) && session.clip_line(2, 0, 0));
    assert(session.assign(0, 0) == SessionController::Result::Ok);
    assert(session.request_capture(2, 0, true) == SessionController::Result::Ok);
    fail_allocations = true;
    assert(session.service_capture());
    assert(session.last_result() == SessionController::Result::ResourceFailure);
    assert(std::strcmp(session.clip_line(2, 0, 0), "value=18") == 0);
    fail_allocations = false;
    assert(session.request_capture(3, 0) == SessionController::Result::Ok);
    assert(session.service_capture() && session.last_result() == SessionController::Result::Ok);
    assert(session.cell_available(3, 0));
    assert(session.request_capture(4, 0) == SessionController::Result::Ok);
    assert(session.assign(0, SessionController::unassigned) == SessionController::Result::Ok);
    assert(session.service_capture() && session.last_result() == SessionController::Result::Stale);
    assert(session.assign(0, 0) == SessionController::Result::Ok);
    for (int index = 0; index < 12; ++index) {
        first.value = 30 + index;
        assert(session.request_capture(2, 0, true) == SessionController::Result::Ok);
        assert(session.service_capture());
    }
    assert(session.capture_history_size() == SessionController::history_capacity);
    for (int index = 0; index < SessionController::history_capacity; ++index) assert(session.undo_capture());
    assert(!session.undo_capture());
    assert(session.request_capture(4, 1) == SessionController::Result::Ok);
    assert(session.service_capture() && session.last_result() == SessionController::Result::NoChanges);
    assert(!session.cell(4, 1)->changes);
    assert(session.request_capture(5, 0) == SessionController::Result::Ok);
    session.reset_project();
    assert(!session.capture_pending() && !session.baseline_ready());
    assert(!session.cell(2, 0)->changes && session.capture_history_size() == 0);
    first.value = 1;
    assert(session.accept_baseline());
    assert(session.assign(0, 2) == SessionController::Result::Ok);
    first.value = 42;
    output.value = 43;
    output.locked = output.system = 1;
    assert(session.request_capture(0, 0) == SessionController::Result::Ok);
    assert(session.service_capture() && session.last_result() == SessionController::Result::Ok);
    assert(SessionController::capture_scope & SL_SCOPE_PROJECT);
    assert(session.cell(0, 0)->changes->size() == 2);
    const char* first_line = session.clip_line(0, 0, 0);
    const char* second_line = session.clip_line(0, 0, 1);
    assert((strcmp(first_line, "pattern~value=42") == 0 && strcmp(second_line, "output~value=43") == 0)
        || (strcmp(second_line, "pattern~value=42") == 0 && strcmp(first_line, "output~value=43") == 0));
    using Result = SessionController::Result;
    first.value = 1;
    output.value = 55;
    assert(session.request_capture(1, 0) == Result::Ok && session.service_capture());
    group.value = 99;
    assert(session.request_recall(0, 0) == Result::Ok);
    assert(session.request_capture(2, 0) == Result::Busy);
    assert(session.service_recall(false) && session.last_result() == Result::Busy);
    assert(first.value == 1 && output.value == 55 && session.active_scene(0) == SessionController::unassigned);
    assert(session.request_recall(0, 0) == Result::Ok && session.service_recall(true));
    assert(session.last_result() == Result::Ok && session.active_scene(0) == 0);
    assert(first.value == 42 && output.value == 43 && group.value == 99);
    assert(session.assign(0, SessionController::unassigned) == Result::Busy);
    assert(session.request_capture(0, 0, true) == Result::Occupied);
    output.setting.recall_enabled = false;
    const int notifications = first.notifications;
    assert(session.request_recall(1, 0) == Result::Ok && session.service_recall(true));
    assert(session.last_result() != Result::Ok && session.active_scene(0) == 0);
    assert(first.value == 42 && output.value == 43 && first.notifications == notifications);
    output.setting.recall_enabled = true;
    assert(session.request_recall(1, 0) == Result::Ok && session.service_recall(true));
    assert(session.last_result() == Result::Ok && session.active_scene(0) == 1);
    assert(first.value == 1 && output.value == 55 && group.value == 99);
    assert(!session.undo_capture());
    assert(session.request_recall(SessionController::unassigned, 0) == Result::Ok);
    fail_allocations = true;
    assert(session.service_recall(true) && session.last_result() != Result::Ok);
    assert(output.value == 55 && session.active_scene(0) == 1);
    fail_allocations = false;
    assert(session.request_recall(SessionController::unassigned, 0) == Result::Ok && session.service_recall(true));
    assert(session.last_result() == Result::Ok && session.active_scene(0) == SessionController::unassigned);
    assert(output.value == 1 && first.value == 1 && group.value == 99 && output.locked == 1 && output.system == 1);
}
`;

const menuFixture = `
#include <functional>
#include <vector>
#include <string>
#include <cstdarg>
#include <algorithm>
#define ENABLE_SCREEN
#define ENABLE_SESSION
#define ATOMIC_BLOCK(mode) if (true)
#define MENU_PERF_PARTIAL_UPDATES 1
#define IF_MENU_PERF_PARTIAL_UPDATES(...) __VA_ARGS__
using std::max;
using std::min;
constexpr uint16_t C_WHITE = 0xffff, BLACK = 0, RED = 0xf800, GREEN = 0x07e0;
constexpr int REDRAW_ON_CUSTOM = 1;
struct Coord { int x, y; };
struct Display {
    int screen_width = 128, cursor_x = 0, cursor_y = 0, rectangles = 0;
    std::string text;
    int width() const { return screen_width; }
    int characterWidth() const { return 6; }
    int currentCharacterWidth() const { return 6; }
    int getRowHeight() const { return 8; }
    int getCursorY() const { return cursor_y; }
    void setTextSize(int) {}
    void setCursor(int x, int y) { cursor_x = x; cursor_y = y; }
    void print(const char* value) {
        assert(cursor_x + static_cast<int>(strlen(value)) * 6 <= width());
        text += value;
    }
    void println(const char* value) { print(value); cursor_y += 8; cursor_x = 0; }
    void printf(const char* format, ...) {
        char output[1024];
        va_list args;
        va_start(args, format);
        vsnprintf(output, sizeof(output), format, args);
        va_end(args);
        const char* newline = strchr(output, '\\n');
        if (newline) {
            output[newline - output] = 0;
            println(output);
        } else print(output);
    }
    void fillRect(int x, int y, int width, int height, uint16_t) {
        assert(x >= 0 && y >= 0 && width > 0 && height > 0 && x + width <= screen_width);
    }
    void drawRect(int x, int y, int width, int height, uint16_t colour) {
        fillRect(x, y, width, height, colour);
        ++rectangles;
    }
} display;
static std::string last_message;
static void menu_set_last_message(const char* text, uint16_t) { last_message = text; }
constexpr uint32_t DEFAULT_FLASH_MESSAGE_MS = 1000;
struct FlashMessage {
    std::string text, source;
    uint16_t colour;
    uint32_t duration;
};
static std::vector<FlashMessage> flash_messages;
static void message_flash(const char* text, const char* source, uint16_t colour, uint32_t duration) {
    last_message = text;
    flash_messages.push_back({text, source, colour, duration});
}
struct page_t { const char* title; };
struct MenuJumpLink {
    page_t* page = nullptr;
    MenuJumpLink() = default;
    explicit MenuJumpLink(page_t* page) : page(page) {}
};
static page_t first_target_page{"First page"};
struct MenuItem {
    const char* label;
    Display* tft = &::display;
    explicit MenuItem(const char* label) : label(label) {}
    virtual ~MenuItem() = default;
    int header(const char*, Coord pos, bool, bool) { return pos.y + 12; }
    void colours(bool, uint16_t, uint16_t) {}
    void add_redraw_policy(int) {}
    virtual int display(Coord pos, bool, bool) { return pos.y; }
    virtual bool check_needs_redraw_custom(bool, bool) { return false; }
    virtual bool action_opened() { return false; }
    virtual bool button_select() { return false; }
    virtual bool button_back() { return false; }
    virtual void on_hidden() {}
    virtual MenuJumpLink get_jump_link(bool) { return MenuJumpLink(); }
};
template<class Value> struct LambdaNumberControl : MenuItem {
    std::function<void(Value)> setter;
    std::function<Value()> getter;
    Value internal_value = 0, maximumDataValue = 0;
    bool go_back_on_select;
    LambdaNumberControl(const char* label, std::function<void(Value)> setter, std::function<Value()> getter,
            void (*)(Value, Value), Value, Value maximum, bool go_back_on_select = false)
        : MenuItem(label), setter(setter), getter(getter), maximumDataValue(maximum),
          go_back_on_select(go_back_on_select) {}
    virtual Value get_current_value() { return getter(); }
    virtual Value get_internal_value() { return internal_value; }
    virtual void set_current_value(Value value) { setter(value); }
    virtual bool action_opened() { internal_value = get_current_value(); return true; }
    virtual bool button_select() { set_current_value(internal_value); return go_back_on_select; }
    virtual const char* getFormattedValue(int32_t) { return ""; }
    virtual const char* getFormattedValue() { return ""; }
    virtual const char* getFormattedInternalValue() { return ""; }
};
struct LambdaToggleControl : MenuItem {
    std::function<void(bool)> setter;
    LambdaToggleControl(const char* label, std::function<void(bool)> setter, std::function<bool()>)
        : MenuItem(label), setter(setter) {}
};
struct LambdaActionItem : MenuItem {
    std::function<void()> callback;
    LambdaActionItem(const char* label, std::function<void()> callback, bool)
        : MenuItem(label), callback(callback) {}
};
struct LambdaActionConfirmItem : LambdaActionItem {
    using LambdaActionItem::LambdaActionItem;
};
struct SubMenuItemBar : MenuItem {
    std::vector<MenuItem*> items;
    SubMenuItemBar(const char* label, bool, bool) : MenuItem(label) {}
    ~SubMenuItemBar() override { for (auto* item : items) delete item; }
    void add(MenuItem* item) { items.push_back(item); }
};
struct Menu {
    std::string page;
    std::vector<MenuItem*> items;
    int selected_page_index = 0, opened_page_index = -1, selected_item_index = -1;
    int before_quickjump_page_index = 2;
    bool session_page_available = true;
    ~Menu() { for (auto* item : items) delete item; }
    void add_page(const char* label, uint16_t, bool, const char*) { page = label; }
    void add(MenuItem* item) { items.push_back(item); }
    int get_page_index_for_name(const char* name) {
        return session_page_available && strcmp(name, "Session") == 0 ? 1 : -1;
    }
    int get_selected_page_index() const { return selected_page_index; }
    int get_opened_page_index() const { return opened_page_index; }
    int get_number_pages() const { return 4; }
    void open_page(unsigned int index) {
        assert(index < static_cast<unsigned int>(get_number_pages()));
        selected_page_index = opened_page_index = index;
        selected_item_index = 0;
    }
    MenuItem* find(const char* label) {
        for (auto* item : items) if (strcmp(item->label, label) == 0) return item;
        return nullptr;
    }
} test_menu;
Menu* menu = &test_menu;
static bool playing = false;
SessionController session_controller(counted_alloc, std::free);
${sessionStatus}
${sessionFocus}
${loadedStateAction}
${sessionActions}
static volatile bool session_page_requested = false;
${sessionPageRequest}
${sessionService}
static void session_navigation_checks() {
    assert(menu->get_selected_page_index() == 0);
    service_session();
    assert(menu->opened_page_index == -1);
    menu->selected_page_index = 1;
    request_session_page();
    service_session();
    assert(menu->get_selected_page_index() == 1 && menu->opened_page_index == 1);
    for (int previous_page : {0, 2, 3}) {
        menu->open_page(previous_page);
        request_session_page();
        assert(menu->get_selected_page_index() == previous_page);
        service_session();
        assert(menu->get_selected_page_index() == 1 && menu->opened_page_index == 1);
        assert(menu->selected_item_index == 0);
        assert(menu->before_quickjump_page_index == 2);
        request_session_page();
        service_session();
        assert(menu->get_selected_page_index() == previous_page);
        assert(menu->before_quickjump_page_index == 2);
    }
    menu->open_page(0);
    request_session_page();
    service_session();
    menu->opened_page_index = -1;
    request_session_page();
    service_session();
    assert(menu->get_selected_page_index() == 1 && menu->opened_page_index == 1);
    request_session_page();
    service_session();
    assert(menu->get_selected_page_index() == 0);
    request_session_page();
    service_session();
    menu->open_page(2);
    request_session_page();
    service_session();
    request_session_page();
    service_session();
    assert(menu->get_selected_page_index() == 2);
    menu->session_page_available = false;
    request_session_page();
    service_session();
    assert(menu->get_selected_page_index() == 2);
    menu->session_page_available = true;
    menu = nullptr;
    request_session_page();
    service_session();
    menu = &test_menu;
    assert(!session_page_requested);
}
uint32_t micros() { return 0; }
static unsigned processed_ticks = 0;
${tickHandlerEntry}
    ++processed_ticks;
}
static bool tick_during_write() {
    const unsigned before = processed_ticks;
    do_tick(before);
    return processed_ticks == before + 1;
}
`;

const menuChecks = `
int main() {
    model_checks();
    Host first, second;
    assert(session_controller.add_target("first", "First long target label with details", &first,
        [](void* host) { return static_cast<Host*>(host)->locked != 0; }, &first,
        [](void* host, bool value) { static_cast<Host*>(host)->locked = value; }, 0,
        [](void*) { return &first_target_page; }));
    assert(session_controller.add_target("second", "Second", &second));
    setup_menu_session();
    assert(menu->page == "Session");
    session_navigation_checks();
    session_report_focus(false);
    assert(flash_messages.back().text == "Lane 1\\nUnassigned");
    assert(flash_messages.back().source == "Session" && flash_messages.back().duration == 1000);
    assert(flash_messages.back().colour == GREEN);
    auto* grid = dynamic_cast<SessionGrid*>(menu->find("Scenes / Clips"));
    auto* target = dynamic_cast<SessionTargetControl*>(menu->find("Lane target"));
    auto* focus = dynamic_cast<SubMenuItemBar*>(menu->find("Focus"));
    auto* captures = dynamic_cast<SubMenuItemBar*>(menu->find("Capture"));
    auto* capture = dynamic_cast<LambdaActionItem*>(captures->items[0]);
    auto* undo = dynamic_cast<LambdaActionItem*>(captures->items[1]);
    auto* accept_baseline = dynamic_cast<LambdaActionItem*>(menu->find("Accept Lane Baseline"));
    auto* playback = dynamic_cast<SubMenuItemBar*>(menu->find("Playback"));
    assert(playback && playback->items.size() == 2);
    auto* launch = dynamic_cast<LambdaActionItem*>(playback->items[0]);
    auto* stop = dynamic_cast<LambdaActionItem*>(playback->items[1]);
    assert(launch && stop);
    assert(grid && target && focus && capture && undo && accept_baseline && menu->find("Captured Diff"));
    auto* learn = make_session_target_learn_control(&first);
    assert(learn->action_opened() && !session_controller.learn_target());
    display.text.clear();
    learn->display({0, 0}, true, true);
    assert(display.text == "Learn this target?");
    assert(!learn->button_select() && session_controller.learn_target());
    display.text.clear();
    learn->display({0, 0}, true, true);
    assert(display.text == "Press APC40 Record");
    assert(!learn->button_back() && !session_controller.learn_target());
    assert(learn->action_opened() && !learn->button_select());
    assert(session_controller.arm_target_learn());
    display.text.clear();
    learn->display({0, 0}, true, true);
    assert(display.text == "Press Track Select");
    learn->on_hidden();
    assert(!session_controller.learn_target() && !session_controller.learn_armed());
    assert(learn->action_opened() && !learn->button_select());
    assert(learn->button_select() && !session_controller.learn_target());
    delete learn;
    assert(grid->check_needs_redraw_custom(false, false));
    assert(!grid->check_needs_redraw_custom(false, false));
    capture->callback();
    assert(!session_controller.capture_pending() && last_message == "Target / baseline unavailable");
    assert(flash_messages.back().duration == 1000 && flash_messages.back().colour == RED);
    assert(target->action_opened());
    assert(std::strcmp(target->getFormattedInternalValue(), "Pick: Unassigned") == 0);
    assert(!target->get_jump_link(false).page && !target->get_jump_link(true).page);   // unassigned: no Go to
    target->internal_value = 0;
    assert(target->get_jump_link(true).page == &first_target_page);                   // candidate's page
    assert(!target->get_jump_link(false).page);
    assert(!session_controller.lane_target(0));
    assert(std::strcmp(target->getFormattedValue(), "Unassigned") == 0);
    assert(std::strncmp(target->getFormattedInternalValue(), "Pick: First long", 16) == 0);
    assert(target->action_opened());
    assert(target->get_internal_value() == -1);
    target->internal_value = 0;
    assert(target->button_select());
    assert(session_controller.lane_target(0));
    assert(target->get_jump_link(false).page == &first_target_page);                  // current target's page
    target->internal_value = 1;
    assert(!target->get_jump_link(true).page);                                        // no page registered
    target->internal_value = 0;
    session_report_focus(true);
    assert(flash_messages.back().text == "Scene 1 / Lane 1\\nFirst long target label with details");
    assert(std::strncmp(target->getFormattedValue(), "First long target", 17) == 0);
    assert(std::strncmp(target->getFormattedInternalValue(), "Pick: First long", 16) == 0);
    playing = true;
    accept_baseline->callback();
    assert(session_controller.lane_baseline_ready(0) && last_message == "Lane baseline accepted");
    assert(grid->check_needs_redraw_custom(false, false));
    auto* lane = dynamic_cast<LambdaNumberControl<int>*>(focus->items[1]);
    lane->set_current_value(2);
    target->set_current_value(0);
    assert(!session_controller.lane_target(1) && last_message == "Target belongs to another lane");
    target->set_current_value(1);
    assert(session_controller.lane_target(1));
    lane->set_current_value(1);
    auto* scene = dynamic_cast<LambdaNumberControl<int>*>(focus->items[0]);
    scene->set_current_value(10);
    assert(session_controller.selected_scene() == 9);
    first.value = 9;
    capture->callback();
    assert(session_controller.capture_pending() && last_message == "Live capture queued");
    assert(flash_messages.back().duration == 0);
    const int before = allocations;
    assert(allocations == before);
    service_session();
    assert(!session_controller.capture_pending() && last_message == "Live clip captured");
    assert(flash_messages.back().duration == 1000 && flash_messages.back().colour == GREEN);
    playing = false;
    assert(session_controller.cell_available(9, 0));
    request_session_capture(false);
    assert(!session_controller.capture_pending() && last_message == "Use menu to overwrite clip");
    assert(grid->check_needs_redraw_custom(false, false));
    assert(!grid->check_needs_redraw_custom(false, false));
    first.locked = 1;
    assert(grid->check_needs_redraw_custom(false, false));
    first.value = 1;
    playing = true;
    first.tick_check = tick_during_write;
    launch->callback();
    assert(session_controller.recall_pending() && first.value == 1 && last_message == "Launch queued");
    assert(flash_messages.back().duration == 0);
    fail_allocations = true;
    assert(service_session_recall() && first.value == 1);
    assert(last_message == "Recall failed: setting / memory");
    assert(flash_messages.back().duration == 1000 && flash_messages.back().colour == RED);
    fail_allocations = false;
    launch->callback();
    assert(service_session_recall() && first.value == 9 && last_message == "Clip active");
    assert(flash_messages.back().duration == 1000 && flash_messages.back().colour == GREEN);
    assert(first.tick_observed);
    accept_baseline->callback();
    assert(last_message == "Stop active lanes first");
    for (int width : {128, 240, 320, 480}) {
        display.screen_width = width;
        display.rectangles = 0;
        display.text.clear();
        grid->display({0, 0}, false, false);
        assert(display.rectangles == 40);
        assert(display.text.find('A') != std::string::npos);
        assert(static_cast<int>(strlen(target->getFormattedValue(0))) * 6 <= width - 16);
        display.text.clear();
        menu->find("Cell")->display({0, 0}, false, false);
        assert(display.text.find("Active clip") != std::string::npos);
        display.text.clear();
        menu->find("Captured Diff")->display({0, 0}, false, false);
        assert(display.text == "value=9");
    }
    scene->set_current_value(6);
    first.tick_observed = false;
    stop->callback();
    assert(last_message == "Stop queued" && flash_messages.back().duration == 0);
    assert(service_session_recall() && first.value == 1 && first.locked == 1 && last_message == "Lane stopped");
    assert(flash_messages.back().duration == 1000 && flash_messages.back().colour == GREEN);
    assert(playing && first.tick_observed);
    undo->callback();
    assert(!session_controller.cell(9, 0)->changes && last_message == "Capture undone");
    session_controller.invalidate_baseline();
    session_accept_loaded_state();
    assert(playing && session_controller.lane_baseline_ready(0));
    session_controller.reset_project();
}
`;

try {
    const cpp = path.join(temporary, 'test.cpp');
    const binary = path.join(temporary, process.platform === 'win32' ? 'test.exe' : 'test');
    fs.writeFileSync(cpp, source);
    const includes = [path.join(root, 'include'), path.join(libraries, 'saveloadlib/test/native/stubs'),
        path.join(libraries, 'saveloadlib/include'), path.join(libraries, 'foundling/include'),
        path.join(libraries, 'functional-vlpp/src')];
    const compile = spawnSync(process.env.CXX || 'g++', ['-std=c++14', '-fsanitize=undefined',
        ...includes.map(directory => '-I' + directory), cpp, '-o', binary], { stdio: 'inherit' });
    if (compile.error || compile.status !== 0) throw compile.error || new Error('Session compilation failed');
    const run = spawnSync(binary, [], { stdio: 'inherit' });
    if (run.error || run.status !== 0) throw run.error || new Error('Session test failed');
    fs.writeFileSync(cpp, source.replace('int main()', 'void model_checks()') + menuFixture + menuImplementation + menuChecks);
    const menuCompile = spawnSync(process.env.CXX || 'g++', ['-std=c++14', '-fsanitize=undefined',
        ...includes.map(directory => '-I' + directory), cpp, '-o', binary], { stdio: 'inherit' });
    if (menuCompile.error || menuCompile.status !== 0) throw menuCompile.error || new Error('Session menu compilation failed');
    const menuRun = spawnSync(binary, [], { stdio: 'inherit' });
    if (menuRun.error || menuRun.status !== 0) throw menuRun.error || new Error('Session menu test failed');
    console.log('Session model, flash feedback, page toggle/opening, live capture/recall/Stop, history and TFT bounds checks passed.');
} finally {
    fs.rmSync(temporary, { recursive: true, force: true });
}