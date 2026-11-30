#include "Config.h"

#if defined(ENABLE_SCREEN) && defined(ENABLE_SESSION)
#include "mymenu.h"
#include "mymenu/menu_session.h"
#include "session_controller.h"
#include "menuitems_lambda.h"
#include "submenuitem_bar.h"
#include "bpm.h"

static int peek_entry = 1;
static int peek_part = 1;

static uint16_t session_lane_colour(uint16_t lane_colour, uint16_t fallback) {
    if (lane_colour != 0)
        return lane_colour;
    return fallback;
}

static uint16_t session_grid_text_colour(
    uint16_t lane_colour,
    bool active,
    bool captured,
    bool available
) {
    if (active)
        return session_lane_colour(lane_colour, GREEN);
    if (captured) {
        return available ? session_lane_colour(lane_colour, GREEN) : RED;
    }
    return C_WHITE;
}

static const char* session_grid_mark(
    bool active,
    bool captured,
    bool available,
    bool lane_assigned
) {
    if (active)
        return "A";
    if (captured)
        return available ? "C" : "!";
    return lane_assigned ? "-" : "?";
}

// Resolves the focused Scene/lane cell and returns one paged line for the peek display.
static const char* selected_clip_line() {
    const auto* cell = session_controller.cell(
        session_controller.selected_scene(), 
        session_controller.selected_lane()
    );
    const int count = cell && cell->changes ? static_cast<int>(cell->changes->size()) : 0;
    peek_entry = max(1, min(peek_entry, count));
    return session_controller.clip_line(
        session_controller.selected_scene(), 
        session_controller.selected_lane(), 
        peek_entry - 1
    );
}

// Shared menu redraw cache for Session rows and details.
class SessionView : public MenuItem {
    #if MENU_PERF_PARTIAL_UPDATES
        uint32_t last_revision = UINT32_MAX;
        uint8_t last_locks = 0;
        int last_entry = 0;
        int last_part = 0;
    #endif
public:
    explicit SessionView(const char* label) : MenuItem(label) {
        IF_MENU_PERF_PARTIAL_UPDATES(add_redraw_policy(REDRAW_ON_CUSTOM);)
    }

    #if MENU_PERF_PARTIAL_UPDATES
        bool check_needs_redraw_custom(bool, bool) override {
            uint8_t locks = 0;
            for (uint8_t lane = 0; lane < SessionController::lane_count; ++lane)
                if (session_controller.lane_locked(lane)) locks |= 1u << lane;
            const bool changed = last_revision != session_controller.revision() || locks != last_locks
                || last_entry != peek_entry || last_part != peek_part;
            last_revision = session_controller.revision();
            last_locks = locks;
            last_entry = peek_entry;
            last_part = peek_part;
            return changed;
        }
    #endif
};

// Displays five Scene rows and the eight lane state marks at the top of Session.
class SessionGrid : public SessionView {
public:
    SessionGrid() : SessionView("Scenes / Clips") {}

    int display(Coord pos, bool selected, bool opened) override {
        pos.y = header(label, pos, selected, opened);
        const int label_width = 24;
        const int cell_width = max(1, (tft->width() - pos.x - label_width) / SessionController::lane_count);
        const int row_height = 18;
        const int first_scene = (session_controller.selected_scene() / 5) * 5;
        tft->setTextSize(1);
        for (uint8_t lane = 0; lane < SessionController::lane_count; ++lane) {
            const int column = pos.x + label_width + lane * cell_width;
            tft->setCursor(column + 3, pos.y);
            colours(
                false,
                session_controller.lane_locked(lane)
                    ? RED
                    : session_lane_colour(session_controller.lane_led_colour(lane), C_WHITE),
                BLACK
            );
            tft->printf("%u", lane + 1);
        }
        pos.y += 12;
        for (int row = 0; row < 5 && first_scene + row < SessionController::scene_count; ++row) {
            const int scene = first_scene + row;
            const int top = pos.y + row * row_height;
            tft->setCursor(pos.x, top + 4);
            colours(false, C_WHITE, BLACK);
            tft->printf("%u", scene + 1);
            for (uint8_t lane = 0; lane < SessionController::lane_count; ++lane) {
                const int column = pos.x + label_width + lane * cell_width;
                const bool focused = (scene == session_controller.selected_scene()) && lane == session_controller.selected_lane();
                const auto* cell = session_controller.cell(scene, lane);
                const bool captured = cell && cell->changes;
                const bool available = session_controller.cell_available(scene, lane);
                const bool active = session_controller.active_scene(lane) == scene;
                tft->fillRect(column, top, cell_width - 2, row_height - 2, BLACK);
                const uint16_t lane_colour = session_controller.lane_led_colour(lane);
                tft->drawRect(column, top, cell_width - 2, row_height - 2,
                    session_lane_colour(lane_colour, focused ? GREEN : C_WHITE));
                tft->setCursor(column + 3, top + 4);
                colours(false, session_grid_text_colour(lane_colour, active, captured, available));
                tft->print(session_grid_mark(
                    active,
                    captured,
                    available,
                    session_controller.lane_target(lane) != nullptr
                ));
            }
        }
        return pos.y + 5 * row_height;
    }
};

// Summarizes the focused cell, key count and whether its lane baseline is ready.
class SessionCellStatus : public SessionView {
public:
    SessionCellStatus() : SessionView("Cell") {}

    int display(Coord pos, bool selected, bool opened) override {
        pos.y = header(label, pos, selected, opened);
        tft->setTextSize(1);
        colours(false, C_WHITE, BLACK);
        tft->setCursor(pos.x, pos.y);
        const uint8_t lane = session_controller.selected_lane();
        const uint8_t scene = session_controller.selected_scene();
        const auto* cell = session_controller.cell(scene, lane);
        if (session_controller.active_scene(lane) == scene) tft->println("Active clip");
        else if (cell && cell->changes)
            tft->println(session_controller.cell_available(scene, lane) ? "Captured" : "Target unavailable");
        else tft->println(session_controller.lane_target(lane) ? "Empty" : "Unassigned");
        tft->printf("Keys: %u\n", cell && cell->changes ? static_cast<unsigned>(cell->changes->size()) : 0);
        tft->println(session_controller.lane_baseline_ready(lane) ? "Lane baseline ready" : "Accept lane baseline");
        return tft->getCursorY();
    }
};

// Renders the captured setting diff without exposing internal ChangeSet implementation.
class SessionPeek : public SessionView {
public:
    SessionPeek() : SessionView("Captured Diff") {}

    int display(Coord pos, bool selected, bool opened) override {
        pos.y = header(label, pos, selected, opened);
        tft->setTextSize(1);
        colours(false, C_WHITE, BLACK);
        const int character_width = max(1, tft->currentCharacterWidth());
        const int width = max(1, (tft->width() - pos.x) / character_width);
        const int row_height = tft->getRowHeight();
        const char* line = selected_clip_line();
        if (!line) line = "Empty";
        const int length = strlen(line);
        const int part_size = width * 3;
        peek_part = max(1, min(peek_part, (length + part_size - 1) / part_size));
        for (int row = 0; row < 3; ++row) {
            const int offset = (peek_part - 1) * part_size + row * width;
            tft->setCursor(pos.x, pos.y + row * row_height);
            if (offset < length) tft->printf("%.*s", width, line + offset);
        }
        return pos.y + 3 * row_height;
    }
};

// Confirms a target, waits for APC Record/Track Select, and can cancel cleanly on exit.
class SessionTargetLearnControl : public SessionView {
    ISaveableSettingHost* host_;
    bool confirmed_ = false;

    bool owns_learn() const {
        const auto* target = session_controller.learn_target();
        return confirmed_ && target && target->host == host_;
    }

public:
    explicit SessionTargetLearnControl(ISaveableSettingHost* host)
        : SessionView("Learn lane assignment"), host_(host) {}

    bool action_opened() override {
        confirmed_ = false;
        return true;
    }

    bool button_select() override {
        if (confirmed_) {
            on_hidden();
            return true;
        }
        confirmed_ = session_controller.queue_target_learn(host_);
        if (!confirmed_) menu_set_last_message("Session target unavailable", RED);
        return !confirmed_;
    }

    bool button_back() override { on_hidden(); return false; }

    void on_hidden() override {
        if (owns_learn()) session_controller.cancel_target_learn();
        confirmed_ = false;
    }

    int display(Coord pos, bool selected, bool opened) override {
        pos.y = header(label, pos, selected, opened);
        if (!opened) return pos.y;

        tft->setTextSize(1);
        colours(false, C_WHITE, BLACK);
        tft->setCursor(pos.x, pos.y);
        const int width = max(1, (tft->width() - pos.x) / max(1, tft->currentCharacterWidth()));

        const char* prompt = nullptr;
        if (!confirmed_) {
            prompt = "Learn this target?";
        } else if (!owns_learn()) {
            prompt = "Learn ended";
        } else if (session_controller.learn_armed()) {
            prompt = "Press Track Select";
        } else {
            prompt = "Press APC40 Record";
        }

        tft->printf("%.*s\n", width, prompt);
        return tft->getCursorY();
    }
};

MenuItem* make_session_target_learn_control(ISaveableSettingHost* host) {
    return new SessionTargetLearnControl(host);
}

// Edits only the selected lane's explicit target assignment.
class SessionTargetControl : public LambdaNumberControl<int> {
    char display_label_[40] = {};
    uint8_t editing_lane_ = 0;

    const char* format_target(int value, const char* prefix = "") {
        const auto* target = value >= 0 ? session_controller.target(static_cast<uint8_t>(value)) : nullptr;
        const int characters = tft ? max(1, (tft->width() - 16) / max(1, tft->characterWidth())) : 39;
        snprintf(display_label_, sizeof(display_label_), 
            "%s%.*s", 
            prefix,
            max(0, characters - static_cast<int>(strlen(prefix))), 
            target ? target->label : "Unassigned"
        );
        return display_label_;
    }

public:
    SessionTargetControl() : LambdaNumberControl<int>("Lane target",
        [](int index) { session_controller.assign(session_controller.selected_lane(),
            index < 0 ? SessionController::unassigned : static_cast<uint8_t>(index)); },
        []() -> int {
            const uint8_t assignment = session_controller.lane_assignment(session_controller.selected_lane());
            return assignment == SessionController::unassigned ? -1 : assignment;
        }, nullptr, -1, SessionController::target_capacity - 1, true) {}

    bool action_opened() override {
        editing_lane_ = session_controller.selected_lane();
        return LambdaNumberControl<int>::action_opened();
    }

    bool button_select() override {
        if (editing_lane_ != session_controller.selected_lane()) {
            menu_set_last_message("Lane changed; reopen target", RED);
            return true;
        }
        return LambdaNumberControl<int>::button_select();
    }

    int get_current_value() override {
        this->maximumDataValue = static_cast<int>(session_controller.target_count()) - 1;
        return LambdaNumberControl<int>::get_current_value();
    }

    void set_current_value(int value) override {
        const auto result = session_controller.assign(session_controller.selected_lane(),
            value < 0 ? SessionController::unassigned : static_cast<uint8_t>(value));
        if (result == SessionController::Result::Overlap)
            menu_set_last_message("Target belongs to another lane", RED);
        else if (result == SessionController::Result::Busy)
            menu_set_last_message("Stop the lane before reassigning", RED);
        else if (result == SessionController::Result::Ok)
            menu_set_last_message(value < 0 ? "Lane unassigned" : "Lane assigned", GREEN);
        this->internal_value = this->get_current_value();
    }

    const char* getFormattedValue(int value) override {
        return format_target(value);
    }

    const char* getFormattedValue() override {
        return format_target(get_current_value());
    }

    const char* getFormattedInternalValue() override {
        return format_target(this->get_internal_value(), "Pick: ");
    }

    // Select: go to the page of the highlighted target (opened) or the lane's current one
    MenuJumpLink get_jump_link(bool opened) override {
        const int value = opened ? this->get_internal_value() : get_current_value();
        const auto* target = value >= 0 ? session_controller.target(static_cast<uint8_t>(value)) : nullptr;
        return MenuJumpLink(target && target->menu_page ? target->menu_page(target->context) : nullptr);
    }
};

// Builds the usable Session page; the controller and APC callbacks share these actions.
void setup_menu_session() {
    menu->add_page("Session", C_WHITE, true, "Project");
    menu->add(new SessionGrid());
    auto* focus = new SubMenuItemBar("Focus", false, true);
    focus->add(new LambdaNumberControl<int>(
        "Scene",
        [](int scene) { session_controller.focus(scene - 1, session_controller.selected_lane()); },
        []() -> int { return session_controller.selected_scene() + 1; },
        nullptr, 
        1, 
        SessionController::scene_count, 
        true
    ));
    focus->add(new LambdaNumberControl<int>("Lane",
        [](int lane) { session_controller.focus(session_controller.selected_scene(), lane - 1); },
        []() -> int { return session_controller.selected_lane() + 1; },
        nullptr, 
        1, 
        SessionController::lane_count, 
        true
    ));
    menu->add(focus);
    menu->add(new SessionTargetControl());
    menu->add(new SessionCellStatus());
    auto* playback = new SubMenuItemBar("Playback", false, true);
    playback->add(new LambdaActionItem("Launch Clip", []() { request_session_recall(false); }, true));
    playback->add(new LambdaActionItem("Stop Lane", []() { request_session_recall(true); }, true));
    menu->add(playback);
    menu->add(new LambdaActionItem("Accept Lane Baseline", []() {
        if (session_controller.has_active_clips() || session_controller.recall_pending()) {
            menu_set_last_message("Stop active lanes first", RED);
            return;
        }
        const uint8_t lane = session_controller.selected_lane();
        if (!session_controller.lane_target(lane)) {
            menu_set_last_message("Assign a lane first", RED);
            return;
        }
        const bool accepted = session_controller.accept_lane_baseline(lane);
        const char* message = accepted ? "Lane baseline accepted" :
            session_controller.last_result() == SessionController::Result::ResourceFailure
                ? "Baseline failed: memory" : "Baseline unavailable";
        menu_set_last_message(message, accepted ? GREEN : RED);
    }, true));
    menu->add(new LambdaToggleControl("Locked",
        [](bool locked) { session_controller.set_lane_locked(session_controller.selected_lane(), locked); },
        []() { return session_controller.lane_locked(session_controller.selected_lane()); }));
    auto* capture = new SubMenuItemBar("Capture", false, true);
    capture->add(new LambdaActionItem("Capture",
        []() { request_session_capture(true); }, true));
    capture->add(new LambdaActionItem("Undo Capture", []() {
        menu_set_last_message(session_controller.undo_capture() ? "Capture undone" : "No undo available", C_WHITE);
    }, true));
    menu->add(capture);
    auto* peek = new SubMenuItemBar("Peek", false, true);
    peek->add(new LambdaNumberControl<int>("Entry", [](int value) { peek_entry = value; peek_part = 1; },
        []() -> int { selected_clip_line(); return peek_entry; }, nullptr, 1, 1024, true));
    peek->add(new LambdaNumberControl<int>("Part", [](int value) { peek_part = value; },
        []() -> int { return peek_part; }, nullptr, 1, 256, true));
    menu->add(peek);
    menu->add(new SessionPeek());
}
#endif