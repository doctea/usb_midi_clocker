#include "project.h"
//#include "storage.h"

#ifdef ENABLE_SD
    EXTMEM char project_load_buffer[PROJECT_LOAD_BUFFER_SIZE];

    // ---- the startup baseline (see project.h) ----
    EXTMEM static char project_baseline_buffer[PROJECT_BASELINE_BUFFER_SIZE];
    static size_t baseline_length = 0;
    static bool baseline_overflowed = false;
    static bool baseline_captured = false;

    // save_recursive()'s output: one line at a time, appended with a newline
    static void append_baseline_line(const char *line) {
        if (baseline_overflowed) {
            return;
        }
        const size_t length = strlen(line);
        if (baseline_length + length + 1 > PROJECT_BASELINE_BUFFER_SIZE) {
            baseline_overflowed = true;
            return;
        }
        memcpy(project_baseline_buffer + baseline_length, line, length);
        baseline_length += length;
        project_baseline_buffer[baseline_length++] = '\n';
    }

    bool capture_project_baseline() {
        baseline_length = 0;
        baseline_overflowed = false;
        baseline_captured = false;
        if (SL_ROOT == nullptr) {
            Serial_println(F("capture_project_baseline: no settings tree yet"));
            return false;
        }

        const uint32_t started = micros();
        char prefix[1] = {0};
        SL_ROOT->save_recursive(prefix, 0, append_baseline_line, PROJECT_BASELINE_SCOPE);
        if (baseline_overflowed) {
            Serial_printf(
                F("capture_project_baseline: more than %u bytes, so no baseline (raise PROJECT_BASELINE_BUFFER_SIZE)\n"),
                (unsigned)PROJECT_BASELINE_BUFFER_SIZE
            );
            baseline_length = 0;
            return false;
        }
        baseline_captured = true;
        Serial_printf(
            F("Startup baseline: %u bytes of %u, captured in %u us\n"),
            (unsigned)baseline_length,
            (unsigned)PROJECT_BASELINE_BUFFER_SIZE,
            (unsigned)(micros() - started)
        );
        return true;
    }

    bool project_baseline_captured() {
        return baseline_captured;
    }

    size_t project_baseline_length() {
        return baseline_length;
    }

    bool apply_project_baseline(sl_scope_t scope) {
        if (
            !baseline_captured
            || SL_ROOT == nullptr
        ) {
            return false;
        }
        return sl_load_from_buffer_into(SL_ROOT, project_baseline_buffer, baseline_length, scope);
    }
#endif

Project *project = new Project();

// for use by menu
void save_project_settings() {
    project->save_project_settings();
}

volatile bool global_load_lock = false;