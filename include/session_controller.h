#pragma once

#include "saveloadlib.h"

struct page_t;  // mymenu page; only passed through, so this header stays display-free

// Owns lane assignments and the RAM-only Scene/Clip state for the Session page.
// The controller queues small requests; foreground code performs tree reads and writes.
class SessionController {
public:
    static constexpr uint8_t lane_count = 8;
    static constexpr uint8_t scene_count = 10;
    static constexpr uint8_t target_capacity = 32;
    static constexpr uint8_t unassigned = 255;
    static constexpr uint8_t history_capacity = 8;
    static constexpr sl_scope_t capture_scope = SL_SCOPE_SCENE | SL_SCOPE_PROJECT | SL_SCOPE_SNAPSHOT;

    // Stable app-level description of one saveable settings subtree.
    struct Target {
        char id[192] = {};
        char label[40] = {};
        ISaveableSettingHost* host = nullptr;
        bool (*is_locked)(void*) = nullptr;
        void (*set_locked)(void*, bool) = nullptr;
        void* context = nullptr;
        uint16_t led_colour = 0;
        page_t* (*menu_page)(void*) = nullptr;     // the target's own page, for "Go to" (menu_jump.h)
    };

    enum class LaneMode : uint8_t {
        Normal,
        Solo,
        Muted
    };

    // Lane assignment and the Clip currently applied to that lane.
    struct Lane {
        uint8_t target = unassigned;
        uint8_t active_scene = unassigned;
        LaneMode mode = LaneMode::Normal;
    };

    // One Scene/lane cell contains a diff, never a copy of the whole target.
    struct Cell {
        SL_SnapshotSet* changes = nullptr;
        uint8_t target = unassigned;
    };

    enum class Result : uint8_t {
        Ok, Invalid, Overlap, Unavailable, Busy, Occupied, NoChanges, ResourceFailure, Stale
    };

    enum class QuantizeMode : uint8_t {
        None,
        EightBars,
        FourBars,
        TwoBars,
        OneBar,
        Quarter,
        Eighth,
        Sixteenth
    };

private:
    struct CaptureHistory {
        Cell previous;
        uint8_t scene = 0;
        uint8_t lane = 0;
    };

    Target targets_[target_capacity];
    Lane lanes_[lane_count];
    Cell cells_[scene_count][lane_count];

    // Baselines and validity belong to targets, not lanes, so reassignment stays safe.
    SL_SnapshotSet* baselines_[target_capacity] = {};
    CaptureHistory history_[history_capacity];
    SL_ChangeSetAlloc alloc_;
    SL_ChangeSetFree free_;
    uint8_t target_count_ = 0;
    uint8_t scene_ = 0;
    uint8_t lane_ = 0;
    uint8_t history_next_ = 0;
    uint8_t history_size_ = 0;
    uint8_t capture_scene_ = 0;
    uint8_t capture_lane_ = 0;
    uint8_t capture_target_ = unassigned;
    uint8_t recall_scene_ = unassigned;
    uint8_t recall_lane_ = unassigned;
    // Request state is published first; capture/recall details are served by service_session().
    uint8_t learn_target_ = unassigned;
    bool learn_armed_ = false;
    bool capture_pending_ = false;
    bool baseline_ready_ = false;
    bool baseline_valid_[target_capacity] = {};
    Result last_result_ = Result::Unavailable;
    QuantizeMode quantize_mode_ = QuantizeMode::OneBar;
    uint32_t revision_ = 0;

    SL_SnapshotSet* make_changeset() {
        void* memory = alloc_(sizeof(SL_SnapshotSet));
        return memory ? new (memory) SL_SnapshotSet(alloc_, free_) : nullptr;
    }

    void destroy_changeset(SL_SnapshotSet*& changes) {
        if (!changes) return;
        changes->~SL_SnapshotSet();
        free_(changes);
        changes = nullptr;
    }

    void clear_recall_state() {
        recall_lane_ = unassigned;
        for (Lane& lane : lanes_) lane.active_scene = unassigned;
    }

    
    // Determines if a setting is eligible for capture.
    // For now, any setting with the label "locked" is considered ineligible for capture.
    // TODO: allow Settings to be marked as non-capturable via a constructor flag or method.
    static bool capture_eligible(SaveableSettingBase* setting, void*) {
        return setting && strcmp(setting->label, "locked") != 0;
    }

    void remember_capture(uint8_t scene, uint8_t lane) {
        CaptureHistory& history = history_[history_next_];
        destroy_changeset(history.previous.changes);
        history.previous = cells_[scene][lane];
        history.scene = scene;
        history.lane = lane;
        history_next_ = (history_next_ + 1) % history_capacity;
        if (history_size_ < history_capacity) ++history_size_;
    }

    static bool owner_relative_path(
        ISaveableSettingHost* current,
        ISaveableSettingHost* owner, 
        const char* prefix,
        char* output, 
        size_t capacity, 
        uint8_t depth = 0
    ) {
        if (!current || !owner || depth >= 32) return false;
        if (current == owner) {
            if (strlen(prefix) >= capacity) return false;
            strcpy(output, prefix);
            return true;
        }
        for (uint8_t index = 0; index < current->child_count; ++index) {
            ISaveableSettingHost* child = current->children[index].host;
            if (!child) continue;
            char next[192];
            const char* segment = child->get_path_segment();
            const int written = snprintf(next, sizeof(next), "%s%s%s", prefix,
                *prefix && *segment ? "~" : "", segment);
            if (written < 0 || static_cast<size_t>(written) >= sizeof(next)) return false;
            if (owner_relative_path(child, owner, next, output, capacity, depth + 1))
                return true;
        }
        return false;
    }

    static bool contains(ISaveableSettingHost* parent, ISaveableSettingHost* child,
            uint8_t depth = 0) {
        if (parent == child) return true;
        if (!parent) return false;
        if (depth >= 32) return true;
        for (uint8_t index = 0; index < parent->child_count; ++index) {
            if (contains(parent->children[index].host, child, depth + 1)) return true;
        }
        return false;
    }

public:
    void (*on_target_learn_start)() = nullptr;

    explicit SessionController(SL_ChangeSetAlloc alloc = nullptr, SL_ChangeSetFree dealloc = nullptr)
        : alloc_(alloc && dealloc ? alloc : sl_changeset_default_alloc),
          free_(alloc && dealloc ? dealloc : sl_changeset_default_free) {}

    SessionController(const SessionController&) = delete;
    SessionController& operator=(const SessionController&) = delete;

    ~SessionController() {
        reset_project();
    }

    uint8_t target_count() const { return target_count_; }
    uint8_t selected_scene() const { return scene_; }
    uint8_t selected_lane() const { return lane_; }
    uint32_t revision() const { return revision_; }
    QuantizeMode quantize_mode() const { return quantize_mode_; }
    bool set_quantize_mode(QuantizeMode mode) {
        if (static_cast<uint8_t>(mode) > static_cast<uint8_t>(QuantizeMode::Sixteenth))
            return false;
        if (quantize_mode_ != mode) {
            quantize_mode_ = mode;
            ++revision_;
        }
        return true;
    }
    static const char* quantize_label(QuantizeMode mode) {
        switch (mode) {
            case QuantizeMode::None: return "Quantize: NONE";
            case QuantizeMode::EightBars: return "Quantize: 8 bars";
            case QuantizeMode::FourBars: return "Quantize: 4 bars";
            case QuantizeMode::TwoBars: return "Quantize: 2 bars";
            case QuantizeMode::OneBar: return "Quantize: 1 bar";
            case QuantizeMode::Quarter: return "Quantize: 1/4";
            case QuantizeMode::Eighth: return "Quantize: 1/8";
            case QuantizeMode::Sixteenth: return "Quantize: 1/16";
            default: return "Quantize: NONE";
        }
    }
    bool baseline_ready() const { return baseline_ready_; }
    bool lane_baseline_ready(uint8_t lane) const {
        return 
            lane < lane_count 
            && lanes_[lane].target < target_count_ 
            && baseline_valid_[lanes_[lane].target];
    }
    bool capture_pending() const { return capture_pending_; }
    bool recall_pending() const { return recall_lane_ != unassigned; }
    bool stop_pending() const { return recall_pending() && recall_scene_ == unassigned; }
    uint8_t queued_scene() const { return recall_pending() ? recall_scene_ : unassigned; }
    uint8_t queued_lane() const { return recall_pending() ? recall_lane_ : unassigned; }
    uint8_t active_scene(uint8_t lane) const {
        return lane < lane_count ? lanes_[lane].active_scene : unassigned;
    }
    LaneMode lane_mode(uint8_t lane) const {
        return lane < lane_count ? lanes_[lane].mode : LaneMode::Normal;
    }
    bool set_lane_mode(uint8_t lane, LaneMode mode) {
        if (lane >= lane_count)
            return false;
        if (lanes_[lane].mode == mode)
            return true;
        lanes_[lane].mode = mode;
        ++revision_;
        return true;
    }
    bool lane_solo_active() const {
        for (const Lane& lane : lanes_) {
            if (lane.mode == LaneMode::Solo)
                return true;
        }
        return false;
    }
    bool lane_available(uint8_t lane) const {
        return lane < lane_count
            && lanes_[lane].target < target_count_
            && lanes_[lane].mode != LaneMode::Muted;
    }
    bool lane_launch_available(uint8_t lane) const {
        if (!lane_available(lane)) return false;
        return !lane_solo_active() || lanes_[lane].mode == LaneMode::Solo;
    }
    bool has_active_clips() const {
        for (const Lane& lane : lanes_)
            if (lane.active_scene != unassigned) return true;
        return false;
    }
    Result last_result() const { return last_result_; }
    uint8_t capture_history_size() const { return history_size_; }

    const Cell* cell(uint8_t scene, uint8_t lane) const {
        return scene < scene_count && lane < lane_count ? &cells_[scene][lane] : nullptr;
    }

    bool cell_available(uint8_t scene, uint8_t lane) const {
        const Cell* selected = cell(scene, lane);
        return selected && selected->changes && lane_target(lane)
            && selected->target == lane_assignment(lane);
    }

    const char* clip_line(uint8_t scene, uint8_t lane, size_t index) const {
        const Cell* selected = cell(scene, lane);
        if (!selected || !selected->changes || index >= selected->changes->size()) return nullptr;
        const size_t slot = index & 1u;
        static char text[2][SL_MAX_LINE];
        static char qualified[2][SL_MAX_LINE];
        const SL_SnapshotEntry& entry = selected->changes->entries[index];
        SL_SnapshotValue snapshot{entry.bytes, entry.size, entry.size};
        if (!entry.setting->snapshot_text(snapshot, text[slot], sizeof(text[slot]))) return nullptr;
        char relative[192] = {};
        const Target* selected_target = target(selected->target);
        if (selected_target && owner_relative_path(selected_target->host, entry.owner, "", relative,
                sizeof(relative))) {
            if (*relative) {
                const int written = snprintf(qualified[slot], sizeof(qualified[slot]), "%s~%s", relative, text[slot]);
                if (written >= 0 && static_cast<size_t>(written) < sizeof(qualified[slot]))
                    return qualified[slot];
                return nullptr;
            }
            return text[slot];
        }
        return nullptr;
    }

    const Target* target(uint8_t index) const {
        return index < target_count_ ? &targets_[index] : nullptr;
    }

    uint16_t lane_led_colour(uint8_t lane) const {
        const Target* selected = lane_target(lane);
        return selected ? selected->led_colour : 0;
    }

    const Target* lane_target(uint8_t lane) const {
        return lane < lane_count ? target(lanes_[lane].target) : nullptr;
    }

    const Target* learn_target() const { return target(learn_target_); }
    bool learn_armed() const { return learn_armed_; }

    // Resolves a menu/host target, but waits for Record and Track Select before assigning a lane.
    bool queue_target_learn(const ISaveableSettingHost* host) {
        for (uint8_t index = 0; index < target_count_; ++index) {
            if (targets_[index].host != host) continue;
            if (on_target_learn_start) on_target_learn_start();
            learn_target_ = index;
            learn_armed_ = false;
            ++revision_;
            return true;
        }
        return false;
    }

    // Record arms the queued target; Track Select in learn mode is the assignment gesture.
    bool arm_target_learn() {
        if (!learn_target()) return false;
        if (!learn_armed_) {
            learn_armed_ = true;
            ++revision_;
        }
        return true;
    }

    // Cancels lane learn without changing existing lane assignments.
    bool cancel_target_learn() {
        if (!learn_target()) return false;
        learn_target_ = unassigned;
        learn_armed_ = false;
        ++revision_;
        return true;
    }

    Result learn_lane(uint8_t lane) {
        if (!learn_armed_) return Result::Unavailable;
        const Result result = assign(lane, learn_target_);
        if (result == Result::Ok) {
            focus(scene_, lane);
            cancel_target_learn();
        }
        return result;
    }

    uint8_t lane_assignment(uint8_t lane) const {
        return lane < lane_count ? lanes_[lane].target : unassigned;
    }

    bool lane_locked(uint8_t lane) const {
        const Target* selected = lane_target(lane);
        return selected && selected->is_locked && selected->is_locked(selected->context);
    }

    // Adds a new target to the session controller with optional locking and menu page callbacks. Returns true if successful.
    bool add_target(
        const char* id, 
        const char* label, 
        ISaveableSettingHost* host,
        bool (*is_locked)(void*) = nullptr, 
        void* context = nullptr,
        void (*set_locked)(void*, bool) = nullptr, 
        uint16_t led_colour = 0,
        page_t* (*menu_page)(void*) = nullptr
    ) {
        if (!id || !*id || !label || !*label || !host || strlen(id) >= sizeof(Target::id)
                || strlen(label) >= sizeof(Target::label)) return false;
        for (uint8_t index = 0; index < target_count_; ++index) {
            if (strcmp(targets_[index].id, id) == 0)
                return targets_[index].host == host;
        }
        for (uint8_t index = 0; index < target_count_; ++index)
            if (targets_[index].host == host) return true;
        if (target_count_ == target_capacity) return false;
        Target& added = targets_[target_count_++];
        strcpy(added.id, id);
        strcpy(added.label, label);
        added.host = host;
        added.is_locked = is_locked;
        added.set_locked = set_locked;
        added.context = context;
        added.led_colour = led_colour;
        added.menu_page = menu_page;
        baseline_ready_ = false;
        clear_recall_state();
        ++revision_;
        return true;
    }

    // Assignments reject parent/child overlap so one lane cannot own state of another lane.
    Result assign(uint8_t lane, uint8_t target_index) {
        if (lane >= lane_count) return Result::Invalid;
        if (target_index != unassigned && target_index >= target_count_) return Result::Unavailable;
        if (lanes_[lane].target != target_index && (active_scene(lane) != unassigned || recall_lane_ == lane))
            return Result::Busy;
        if (target_index != unassigned) {
            for (uint8_t index = 0; index < lane_count; ++index) {
                const Target* other = lane_target(index);
                if (index == lane || !other) continue;
                ISaveableSettingHost* requested = targets_[target_index].host;
                if (contains(requested, other->host) || contains(other->host, requested))
                    return Result::Overlap;
            }
        }
        if (lanes_[lane].target != target_index) {
            lanes_[lane].target = target_index;
            ++revision_;
        }
        return Result::Ok;
    }

    bool focus(uint8_t scene, uint8_t lane) {
        if (scene >= scene_count || lane >= lane_count) return false;
        if (scene != scene_ || lane != lane_) {
            scene_ = scene;
            lane_ = lane;
            ++revision_;
        }
        return true;
    }

    // Clears project-owned Clips, history and live lane state without touching firmware targets.
    void reset_project() {
        cancel_target_learn();
        capture_pending_ = false;
        baseline_ready_ = false;
        clear_recall_state();
        for (auto& row : cells_)
            for (Cell& cell : row) {
                destroy_changeset(cell.changes);
                cell.target = unassigned;
            }
        for (CaptureHistory& history : history_) {
            destroy_changeset(history.previous.changes);
        }
        history_next_ = history_size_ = 0;
        for (SL_SnapshotSet*& baseline : baselines_) destroy_changeset(baseline);
        memset(baseline_valid_, 0, sizeof(baseline_valid_));
        for (Lane& lane : lanes_) {
            lane.target = unassigned;
            lane.mode = LaneMode::Normal;
        }
        scene_ = lane_ = 0;
        quantize_mode_ = QuantizeMode::OneBar;
        last_result_ = Result::Unavailable;
        ++revision_;
    }

    // Live project/Snapshot loads invalidate old reference state until it is accepted again.
    void invalidate_baseline() {
        baseline_ready_ = false;
        memset(baseline_valid_, 0, sizeof(baseline_valid_));
        capture_pending_ = false;
        clear_recall_state();
        last_result_ = Result::Unavailable;
        ++revision_;
    }

    // Full baseline refresh is transactional: no target is published unless all targets stage.
    bool accept_baseline() {
        capture_pending_ = false;
        baseline_ready_ = false;
        memset(baseline_valid_, 0, sizeof(baseline_valid_));
        clear_recall_state();
        SL_SnapshotSet* staged[target_capacity] = {};
        bool ok = true;
        for (uint8_t index = 0; index < target_count_ && ok; ++index) {
            staged[index] = make_changeset();
            ok = staged[index] && staged[index]->capture_host(
                targets_[index].host,
                capture_scope, 
                capture_eligible
            );
        }
        if (ok) {
            for (uint8_t index = 0; index < target_count_; ++index) {
                destroy_changeset(baselines_[index]);
                baselines_[index] = staged[index];
                staged[index] = nullptr;
                baseline_valid_[index] = true;
            }
        }
        for (SL_SnapshotSet*& changes : staged) destroy_changeset(changes);
        baseline_ready_ = ok;
        last_result_ = ok ? Result::Ok : Result::ResourceFailure;
        ++revision_;
        return ok;
    }

    // Lane baseline is the foreground snapshot used for later capture of that lane's target.
    bool accept_lane_baseline(uint8_t lane) {
        if (lane >= lane_count) {
            last_result_ = Result::Invalid;
            return false;
        }
        if (lanes_[lane].target >= target_count_) {
            last_result_ = Result::Unavailable;
            return false;
        }
        if (recall_pending()) {
            last_result_ = Result::Busy;
            return false;
        }
        const uint8_t target = lanes_[lane].target;
        SL_SnapshotSet* staged = make_changeset();
        if (!staged || !staged->capture_host(targets_[target].host,
                capture_scope, capture_eligible)) {
            destroy_changeset(staged);
            last_result_ = Result::ResourceFailure;
            ++revision_;
            return false;
        }
        destroy_changeset(baselines_[target]);
        baselines_[target] = staged;
        baseline_valid_[target] = true;
        baseline_ready_ = true;
        last_result_ = Result::Ok;
        ++revision_;
        return true;
    }

    // Queues capture with validation only; tree traversal happens later in service_capture().
    Result request_capture(uint8_t scene, uint8_t lane, bool overwrite = false) {
        if (scene >= scene_count || lane >= lane_count) return Result::Invalid;
        if (capture_pending_ || recall_pending()) return Result::Busy;
        const uint8_t target = lane_assignment(lane);
        if (target >= target_count_ || !baseline_valid_[target]) return Result::Unavailable;
        if (cells_[scene][lane].changes && (!overwrite || active_scene(lane) == scene))
            return Result::Occupied;
        capture_scene_ = scene;
        capture_lane_ = lane;
        capture_target_ = lane_assignment(lane);
        capture_pending_ = true;
        ++revision_;
        return Result::Ok;
    }

    // Samples the live target and stores only keys that differ from its accepted baseline.
    bool service_capture() {
        if (!capture_pending_) return false;
        capture_pending_ = false;
        if (capture_target_ >= target_count_ || !baseline_valid_[capture_target_]
                || capture_target_ != lane_assignment(capture_lane_))
            last_result_ = Result::Stale;
        else {
            SL_SnapshotSet current(alloc_, free_);
            SL_SnapshotSet* captured = make_changeset();
            if (
                !captured 
                || !current.capture_host(targets_[capture_target_].host, capture_scope, capture_eligible)
                || !captured->replace_with_diff(*baselines_[capture_target_], current)
            ) {
                destroy_changeset(captured);
                last_result_ = Result::ResourceFailure;
            } else {
                remember_capture(capture_scene_, capture_lane_);
                Cell& selected = cells_[capture_scene_][capture_lane_];
                selected.changes = captured;
                selected.target = capture_target_;
                if (captured->size() == 0) {
                    destroy_changeset(selected.changes);
                    selected.target = unassigned;
                    last_result_ = Result::NoChanges;
                } else {
                    last_result_ = Result::Ok;
                }
            }
        }
        ++revision_;
        return true;
    }

    bool undo_capture() {
        if (!history_size_ || capture_pending_ || recall_pending()) return false;
        const uint8_t previous = (history_next_ + history_capacity - 1) % history_capacity;
        CaptureHistory& history = history_[previous];
        if (active_scene(history.lane) == history.scene) return false;
        history_next_ = previous;
        Cell& selected = cells_[history.scene][history.lane];
        destroy_changeset(selected.changes);
        selected = history.previous;
        history.previous.changes = nullptr;
        --history_size_;
        ++revision_;
        return true;
    }

    // Launch/Stop requests queue no tree writes here.
    Result request_recall(uint8_t scene, uint8_t lane) {
        if (lane >= lane_count || (scene >= scene_count && scene != unassigned)) return Result::Invalid;
        if (capture_pending_ || recall_pending()) return Result::Busy;
        if (
            lane_assignment(lane) >= target_count_ 
            || !baseline_valid_[lane_assignment(lane)]
            || (scene == unassigned ? active_scene(lane) == unassigned : !cell_available(scene, lane))
        ) {
            return Result::Unavailable;
        }
        recall_scene_ = scene;
        recall_lane_ = lane;
        ++revision_;
        return Result::Ok;
    }

    // Prepares outgoing and incoming diffs, then transactionally applies Launch or Stop.
    bool service_recall(bool state_serialized) {
        if (!recall_pending()) return false;
        const uint8_t lane = recall_lane_;
        recall_lane_ = unassigned;
        const uint8_t previous = active_scene(lane);
        const bool stopping = recall_scene_ == unassigned;
        const auto* selected = lane_target(lane);
        if (!state_serialized) {
            last_result_ = Result::Busy;
        } else if (
            lane_assignment(lane) >= target_count_ 
            || !baseline_valid_[lane_assignment(lane)]
            || !selected 
            || (stopping && previous == unassigned)
            || (!stopping && !cell_available(recall_scene_, lane))
            || (previous != unassigned && !cell_available(previous, lane))
        ) {
            last_result_ = Result::Stale;
        } else {
            const auto* baseline = baselines_[lane_assignment(lane)];
            const auto* outgoing = previous == unassigned ? nullptr : cells_[previous][lane].changes;
            const auto* incoming = stopping ? nullptr : cells_[recall_scene_][lane].changes;
            SL_SnapshotSet transition(alloc_, free_);
            if (
                !transition.replace_with_transition(*baseline, outgoing, incoming)
                || !transition.apply_strict()
            ) {
                last_result_ = Result::ResourceFailure;
            } else {
                lanes_[lane].active_scene = recall_scene_;
                last_result_ = Result::Ok;
            }
        }
        ++revision_;
        return true;
    }

    bool set_lane_locked(uint8_t lane, bool locked) {
        const Target* selected = lane_target(lane);
        if (!selected || !selected->set_locked) return false;
        selected->set_locked(selected->context, locked);
        ++revision_;
        return true;
    }
};

extern SessionController session_controller;
void setup_session_targets(ISaveableSettingHost* root);
void session_accept_loaded_state();
void service_session();
void request_session_page();
bool session_page_selected();
void session_report_status(const char* message, bool success, bool flash = true);
void session_report_focus(bool include_scene);
void request_session_capture(bool overwrite);
void request_session_recall(bool stop);