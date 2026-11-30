#include "Config.h"

#ifdef ENABLE_SESSION
#include "session_controller.h"
#include "sequencer/Base/Patterns.h"
#include "behaviours/behaviour_euclidianrhythms.h"
#include "behaviours/behaviour_turingmachine.h"
#include "bpm.h"
#include "arranger.h"
#ifdef ENABLE_SCREEN
    #include "menu.h"
#endif
#ifdef ENABLE_PARAMETERS_MIDI_LEARN
    #include "ParameterManager.h"
#endif
#include <cstddef>
#include <util/atomic.h>

// Session allocations share this 1 MiB budget and prefer external PSRAM.
static constexpr size_t session_memory_limit = 1024 * 1024;
static size_t session_memory_used = 0;
static volatile bool session_page_requested = false;

struct alignas(std::max_align_t) SessionAllocation {
    size_t size;
};

static void* session_allocate(size_t size) {
    if (size > session_memory_limit - session_memory_used
            || sizeof(SessionAllocation) > session_memory_limit - session_memory_used - size) return nullptr;
    const size_t total = size + sizeof(SessionAllocation);
    void* memory = extmem_malloc(total);
    if (!memory) memory = malloc(total);
    if (!memory) return nullptr;
    auto* allocation = static_cast<SessionAllocation*>(memory);
    allocation->size = total;
    session_memory_used += total;
    return allocation + 1;
}

static void session_free(void* memory) {
    if (!memory) return;
    auto* allocation = static_cast<SessionAllocation*>(memory) - 1;
    session_memory_used -= allocation->size;
    if (reinterpret_cast<uintptr_t>(allocation) >= 0x70000000u) extmem_free(allocation);
    else free(allocation);
}

SessionController session_controller(session_allocate, session_free);
static_assert(SessionController::scene_count == NUM_SONG_SECTIONS, "Session rows must match arranger sections");

// Finds the stable settings-tree path used to identify a Session target.
static bool find_session_target_path(ISaveableSettingHost* current, ISaveableSettingHost* target,
        const char* prefix, char* output, size_t capacity, uint8_t depth = 0) {
    if (!current || depth >= 32) return false;
    char path[192];
    const char* segment = current->get_path_segment();
    const int length = snprintf(path, sizeof(path), "%s%s%s", prefix,
        *prefix && *segment ? "~" : "", segment);
    if (length < 0 || static_cast<size_t>(length) >= sizeof(path)) return false;
    if (current == target) {
        if (strlen(path) >= capacity) return false;
        strcpy(output, path);
        return true;
    }
    for (uint8_t index = 0; index < current->child_count; ++index) {
        if (find_session_target_path(current->children[index].host, target, path,
                output, capacity, depth + 1)) return true;
    }
    return false;
}

// Registers a pattern plus its existing lock setter, label and settings path.
static void add_session_pattern(ISaveableSettingHost* root, BasePattern* pattern,
        const char* group, uint8_t index) {
    if (!pattern) return;
    char path[192];
    if (!find_session_target_path(root, pattern, "", path, sizeof(path))) return;
    char label[40];
    const char* output = pattern->get_output_label();
    snprintf(label, sizeof(label), "%s %u %.24s", group, index + 1, output ? output : "Pattern");
    session_controller.add_target(path, label, pattern,
        [](void* context) { return static_cast<BasePattern*>(context)->is_locked(); }, pattern,
        [](void* context, bool locked) { static_cast<BasePattern*>(context)->set_locked(locked); },
        #ifdef ENABLE_SCREEN
            pattern->get_colour(),
            [](void* context) { return static_cast<BasePattern*>(context)->menu_page; }
        #else
            0
        #endif
    );
}

#ifdef ENABLE_PARAMETERS_MIDI_LEARN
static void setup_session_learn() {
    parameter_manager->on_midi_learn_start = [] { session_controller.cancel_target_learn(); };
    session_controller.on_target_learn_start = [] { parameter_manager->stop_midi_learn(); };
}
#endif

// Discovers the supported firmware targets once and attaches app-owned lock behavior.
void setup_session_targets(ISaveableSettingHost* root) {
    #ifdef ENABLE_PARAMETERS_MIDI_LEARN
        setup_session_learn();
    #endif
    #ifdef ENABLE_EUCLIDIAN
        if (behaviour_euclidianrhythms) {
            char path[192];
            if (find_session_target_path(root, behaviour_euclidianrhythms, "", path, sizeof(path))) {
                session_controller.add_target(path, "Euclidean Behaviour", behaviour_euclidianrhythms,
                    [](void* context) {
                        auto* behaviour = static_cast<VirtualBehaviour_EuclidianRhythms*>(context);
                        const uint8_t count = behaviour->get_lock_target_count();
                        for (uint8_t index = 0; index < count; ++index)
                            if (!behaviour->get_lock_target(index)->is_locked()) return false;
                        return count != 0;
                    }, behaviour_euclidianrhythms,
                    [](void* context, bool locked) {
                        static_cast<VirtualBehaviour_EuclidianRhythms*>(context)->set_all_patterns_locked(locked);
                    }
                    #ifdef ENABLE_SCREEN
                        , behaviour_euclidianrhythms->get_endpoint_owner_colour()
                        , [](void* context) -> page_t* {
                            const int16_t index = static_cast<VirtualBehaviour_EuclidianRhythms*>(context)->routing_page_index;
                            return index >= 0 ? menu->get_page(index) : nullptr;
                        }
                    #else
                        , 0
                    #endif
                );
            }
            for (uint8_t index = 0; index < behaviour_euclidianrhythms->get_lock_target_count(); ++index)
                add_session_pattern(root, behaviour_euclidianrhythms->get_lock_target(index), "Euclid", index);
        }
    #endif
    #ifdef ENABLE_TURINGMACHINE
        if (behaviour_turingmachine) {
            for (uint8_t index = 0; index < behaviour_turingmachine->get_session_target_count(); ++index)
                add_session_pattern(root, behaviour_turingmachine->get_session_target(index), "Turing", index);
        }
    #endif
}

void session_accept_loaded_state() {
    session_controller.accept_baseline();
}

// Hardware callbacks set this flag instead of opening menu state directly.
void request_session_page() {
    session_page_requested = true;
}

bool session_page_selected() {
    #ifdef ENABLE_SCREEN
        const auto* page = menu ? menu->get_selected_page() : nullptr;
        return page && strcmp(page->title, "Session") == 0;
    #else
        return false;
    #endif
}

void session_report_status(const char* message, bool success, bool flash) {
	#ifdef ENABLE_SCREEN
        message_flash(
            message,
            "Session",
            success ? GREEN : RED,
            flash ? DEFAULT_FLASH_MESSAGE_MS : 0
        );
	#endif
    Serial_println(message);
}

void session_report_focus(bool include_scene) {
    const uint8_t lane = session_controller.selected_lane();
    const auto* target = session_controller.lane_target(lane);
    const char* label = target ? target->label : "Unassigned";
    char message[96];
    if (include_scene) {
        snprintf(
            message,
            sizeof(message),
            "Scene %u / Lane %u\n%.39s",
            (unsigned)session_controller.selected_scene() + 1,
            (unsigned)lane + 1,
            label
        );
    } else {
		snprintf(
			message,
			sizeof(message),
			"Lane %u\n%.39s",
			(unsigned)lane + 1,
			label
		);
	}
	session_report_status(message, true);
}

// Controller-facing Capture request: validates immediately and queues foreground work.
void request_session_capture(bool overwrite) {
    const auto result = session_controller.request_capture(session_controller.selected_scene(),
        session_controller.selected_lane(), overwrite);
    const char* message = "Target / baseline unavailable";
    switch (result) {
        case SessionController::Result::Ok: message = playing ? "Live capture queued" : "Capture queued"; break;
        case SessionController::Result::Busy: message = "Session action already queued"; break;
        case SessionController::Result::Occupied: message = "Use menu to overwrite clip"; break;
        default: break;
    }
    bool ok = result == SessionController::Result::Ok;
    session_report_status(message, ok, !ok);
}

// Launch/Stop requests queue foreground work.
void request_session_recall(bool stop) {
    const auto result = session_controller.request_recall(
        stop ? SessionController::unassigned : session_controller.selected_scene(),
        session_controller.selected_lane());
    const char* message = stop ? "No active clip to stop" : "Clip / baseline unavailable";
    if (result == SessionController::Result::Busy) message = "Session action already queued";
    if (result == SessionController::Result::Ok) message = stop ? "Stop queued" : "Launch queued";
    bool ok = result == SessionController::Result::Ok;
    session_report_status(message, ok, !ok);    
}

static bool service_session_recall() {
    if (!session_controller.recall_pending()) return false;
    const bool stop = session_controller.stop_pending();
    const bool serviced = session_controller.service_recall(true);
    if (!serviced) return false;
    const auto result = session_controller.last_result();
    const char* message = "Recall failed: setting / memory";
    if (result == SessionController::Result::Stale) message = "Recall state changed";
    if (result == SessionController::Result::Ok) message = stop ? "Lane stopped" : "Clip active";
    session_report_status(message, result == SessionController::Result::Ok);
    return true;
}

// Foreground loop entry: open pages, apply recall, then serialize pending capture work.
void service_session() {
    bool open_page = false;

    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        open_page = session_page_requested;
        session_page_requested = false;
    }

    #ifdef ENABLE_SCREEN
        static int16_t previous_session_page_index = -1;
        if (open_page && menu) {
            const int16_t session_page_index = menu->get_page_index_for_name("Session");
            if (session_page_index >= 0) {
                if (
                    session_page_index == menu->get_selected_page_index()
                    && session_page_index == menu->get_opened_page_index()
                    && previous_session_page_index >= 0
                    && previous_session_page_index < menu->get_number_pages()
                ) {
                    // switch back to the previous page if the session page is currently selected and opened
                    menu->open_page(previous_session_page_index);
                    previous_session_page_index = -1;
                } else {
                    if (session_page_index != menu->get_selected_page_index()) {
                        previous_session_page_index = menu->get_selected_page_index();
                    }
                    menu->open_page(session_page_index);
                }
            }
        }
    #endif

    if (service_session_recall()) return;
    if (!session_controller.capture_pending()) return;
    if (!session_controller.service_capture()) return;

    const char* message = "Capture unavailable";
    switch (session_controller.last_result()) {
        case SessionController::Result::Ok: message = playing ? "Live clip captured" : "Clip captured"; break;
        case SessionController::Result::NoChanges: message = "No changes from baseline"; break;
        case SessionController::Result::ResourceFailure: message = "Capture failed: memory / state"; break;
        case SessionController::Result::Stale: message = "Capture cancelled: target changed"; break;
        default: break;
    }

    session_report_status(
        message, 
        (
            session_controller.last_result() == SessionController::Result::Ok
            || session_controller.last_result() == SessionController::Result::NoChanges
        )
    );
}
#endif