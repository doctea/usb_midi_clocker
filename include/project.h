#pragma once

#include "Config.h"

#include "storage.h"
#include "legacy_names.h"
#include "project_index.h"
#include "project_backup.h"
#include "alloc_counter.h"
#include "sd_listing.h"
#include "bpm.h"
#include "session/session_scene_context.h"     // defines SESSION_SCENE_CONTEXTS if it's built

// How many ticks before the end of a phrase a queued project load switches in. The clock
// interrupt only raises a flag on that tick; the main loop does the switch, which must finish
// before the next phrase's first tick. 1 = on the phrase's last tick.
#ifndef PROJECT_SWITCH_TICKS_EARLY
    #define PROJECT_SWITCH_TICKS_EARLY 1
#endif
#ifdef ENABLE_LOOPER
#include "midi/midi_looper.h"
#endif

#include "midi/midi_mapper_matrix_manager.h"
#include "behaviours/behaviour_manager.h"

#include "mymenu/menu_fileviewers.h"

#define NUM_SCENE_SLOTS_PER_PROJECT   16
#define NUM_LOOP_SLOTS_PER_PROJECT    8

using namespace storage;

#ifdef ENABLE_LOOPER
    extern MIDITrack midi_loop_track;
#endif
#ifdef ENABLE_DRUM_LOOPER
    extern MIDITrack drums_loop_track;
#endif

extern volatile bool global_load_lock;

#ifdef ENABLE_SD
    // project.txt is read whole into this (PSRAM) and then applied, so the read and the
    // apply can be timed apart, and later done at different moments (src/project.cpp)
    #ifndef PROJECT_LOAD_BUFFER_SIZE
        #define PROJECT_LOAD_BUFFER_SIZE (131072)
    #endif
    extern char project_load_buffer[PROJECT_LOAD_BUFFER_SIZE];
#endif

#ifdef ENABLE_SD
    // The baseline: every setting except the SYSTEM ones, as they were at startup, kept as text in
    // PSRAM in the same form as a project file (src/project.cpp). A new song starts from it.
    // Applying it uses the normal file loader on the buffer, so it doesn't allocate.
    #ifndef PROJECT_BASELINE_BUFFER_SIZE
        #define PROJECT_BASELINE_BUFFER_SIZE (262144)
    #endif
    static constexpr sl_scope_t PROJECT_BASELINE_SCOPE = (sl_scope_t)(SL_SCOPE_ALL & ~SL_SCOPE_SYSTEM);

    // Once, at boot, after the settings tree is set up and before the first project loads
    bool capture_project_baseline();
    bool project_baseline_captured();
    size_t project_baseline_length();
    // Puts the settings in scope back as they were at startup. Doesn't reset the routing matrix first.
    bool apply_project_baseline(sl_scope_t scope);
#endif

// How long each part of the last project load took, in microseconds
struct ProjectLoadTimes {
    uint32_t folders = 0;
    uint32_t read = 0;
    uint32_t apply = 0;
    uint32_t clips = 0;
    uint32_t slots = 0;
    uint32_t behaviours = 0;
    uint32_t viewer = 0;        // the Project page's file viewer reading project.txt again
    bool buffered = false;      // false: project.txt didn't fit the buffer, so it was loaded directly

    // operator new / delete calls during the load (direct malloc() isn't counted)
    AllocCounts apply_allocs;
    AllocCounts clips_allocs;
    AllocCounts total_allocs;
};

#ifdef ENABLE_SESSION
    // Session clips are saved and loaded with the project (src/session/session_clips.cpp)
    bool session_clips_save(int project_number);
    void session_clips_load(int project_number);
    // True just before project.txt is written, false after: lanes playing a clip then save the
    // settings from before it launched, not the clip's
    void session_clips_saving_project(bool saving);
    // Lanes whose playing pad has tweaks that aren't stored in it yet; a reload launches row 1,
    // so those tweaks would be lost. Main loop only.
    uint8_t session_clips_unstored_lane_count();
    // Stores those tweaks into their playing pads; returns how many lanes. Call before session_clips_save().
    uint8_t session_clips_store_unstored();
    // Or makes those lanes' sound the project's; the clips stay as they are. Returns how many lanes.
    uint8_t session_clips_unstored_to_project();

    // Preparing a project's clips while the current ones play, then switching them in (for loading at
    // the next phrase). Preparing touches nothing live. Call commit in the same main-loop pass as
    // applying the new project's settings: if loop() runs in between, it sees the lanes' behaviours
    // change and clears their clips.
    void session_clips_stage_begin(int project_number);    // lists the clips folder; cancels any earlier staging
    bool session_clips_stage_step();                        // reads and builds one clip; false when nothing is left
    void session_clips_stage_commit();                      // the switch: swaps the clips in and launches row 1
    void session_clips_stage_cancel();                      // drops what was prepared
    bool session_clips_staging();
#endif

// When saving, what to do with tweaks that aren't stored anywhere: to lanes playing a clip, and to
// modulation. None of them changes what you hear.
enum class SaveTweaks : uint8_t {
    STORE,          // into the playing clips and scene
    TO_PROJECT,     // into the project, underneath the clips and scenes
    LEAVE_OUT,      // not saved, so loading the project loses them
};

class Project : public SHDynamic<0, 8> {
    bool scene_slot_has_file[NUM_SCENE_SLOTS_PER_PROJECT];
    #ifdef ENABLE_LOOPER
    bool loop_slot_has_file[NUM_LOOP_SLOTS_PER_PROJECT];
    #endif

    bool debug = false;

    #ifdef ENABLE_LOOPER
    MIDITrack *temp_loop = new MIDITrack();
    #endif

    #ifdef ENABLE_SD
        // Marks which numbered files ("<prefix><n><suffix>", eg sequence3.txt) are in the folder.
        // Lists the folder once, which is much quicker than asking SD.exists() about each name.
        struct NumberedFilesSearch {
            const char *prefix;
            const char *suffix;
            bool *found;
            unsigned int count;
        };

        static bool mark_numbered_file(const char *name, bool is_directory, void *context) {
            NumberedFilesSearch *search = static_cast<NumberedFilesSearch *>(context);
            const int number = parse_numbered_name(name, search->prefix, search->suffix);
            if (
                is_directory
                || number < 0
                || number >= (int)search->count
            ) {
                return true;
            }
            search->found[number] = true;
            return true;
        }

        static void find_numbered_files(
            const char *folder,
            const char *prefix,
            const char *suffix,
            bool *found,
            unsigned int count
        ) {
            for (unsigned int i = 0 ; i < count ; i++) {
                found[i] = false;
            }
            NumberedFilesSearch search = {prefix, suffix, found, count};
            sd_list_folder(folder, mark_numbered_file, &search);
        }

        static void print_found_slots(const char *what, const bool *found, unsigned int count) {
            Serial_printf(F("%s slots with files:"), what);
            unsigned int found_count = 0;
            for (unsigned int i = 0 ; i < count ; i++) {
                if (!found[i]) {
                    continue;
                }
                Serial_printf(F(" %u"), i);
                found_count++;
            }
            if (found_count == 0) {
                Serial_printf(F(" none"));
            }
            Serial_printf(F("\n"));
        }
    #endif

    void initialise_scene_slots() {
        #ifdef ENABLE_SD
            char folder[MAX_FILEPATH];
            snprintf(folder, MAX_FILEPATH, FILEPATH_SCENE_FOLDER_FORMAT, this->current_project_number);
            find_numbered_files(
                folder,
                "sequence",
                ".txt",
                scene_slot_has_file,
                NUM_SCENE_SLOTS_PER_PROJECT
            );
            print_found_slots("Snapshot", scene_slot_has_file, NUM_SCENE_SLOTS_PER_PROJECT);
        #else
            for (unsigned int i = 0 ; i < NUM_SCENE_SLOTS_PER_PROJECT ; i++) {
                scene_slot_has_file[i] = false;
            }
            Serial_println("ENABLE_SD not defined, so pattern slots not initialised");
        #endif
    }
    #ifdef ENABLE_LOOPER
    void initialise_loop_slots(bool quick = true) {
        //MIDITrack temp_track = MIDITrack(&MIDIOutputWrapper(midi_out_bitbox, BITBOX_MIDI_CHANNEL));
        temp_loop->bitmap_enabled = false;
        #ifdef ENABLE_SD
        char folder[MAX_FILEPATH];
        snprintf(folder, MAX_FILEPATH, FILEPATH_LOOP_FOLDER_FORMAT, this->current_project_number);
        find_numbered_files(
            folder,
            "loop",
            ".txt",
            loop_slot_has_file,
            NUM_LOOP_SLOTS_PER_PROJECT
        );
        for (unsigned int i = 0 ; i < NUM_LOOP_SLOTS_PER_PROJECT ; i++) {
            if (!quick && loop_slot_has_file[i]) {        // test whether file is actually empty or not
                Serial_printf(F("initialise_loop_slots: checking if loop slot %i is actually empty...\n"), i);
                temp_loop->load_loop(this->current_project_number, i);
                Serial_printf(F("initialise_loop_slots: loaded loop ok\n")); Serial_flush();
                if (temp_loop->count_events()==0)
                    loop_slot_has_file[i] = false;
                Serial_printf(F("initialise_loop_slots: did count_events\n"));
            }
        }
        print_found_slots("Loop", loop_slot_has_file, NUM_LOOP_SLOTS_PER_PROJECT);
        temp_loop->clear_all();
        #else
            for (unsigned int i = 0 ; i < NUM_LOOP_SLOTS_PER_PROJECT ; i++) {
                loop_slot_has_file[i] = false;
            }
            Serial_println("ENABLE_SD not defined, so loop slots not initialised");
        #endif
    }
    #endif
    public:
        ISaveableSettingHost* save_tree = nullptr;  // set by setup_saveloadlib() after construction
        int current_project_number = 0;

        int selected_scene_number = 0;
        int loaded_scene_number = -1;

        #ifdef ENABLE_LOOPER
        int selected_loop_number = 0;
        volatile int loaded_loop_number = -1;
        #endif

        bool load_matrix_mappings = true;
        bool load_clock_settings = true;
        bool load_sequencer_settings = true;
        bool load_behaviour_options = true;
        bool load_parameter_input_options = true;

        Project() {
            //initialise_scene_slots();
            this->set_path_segment("project");
        }

        // ---- saveloadlib integration ----
        // Registers project-scope scalar settings so they are saved/loaded when
        // sl_save_to_linkedlist / sl_load_from_file is called with SL_SCOPE_PROJECT.
        // Called automatically by sl_setup_all() via SettingsRoot::setup_saveable_settings().
        virtual void setup_saveable_settings() override {
            register_setting(new LSaveableSetting<int>(
                "project_id", "Project", nullptr,
                [this](int v) { /* id on load is informational; project number set by caller */ },
                [this]() -> int { return this->current_project_number; }
            ), SL_SCOPE_PROJECT, false);
            register_setting(new VarSetting<bool>(
                "auto_advance_scene", "Project", &this->auto_advance_scene
            ), SL_SCOPE_PROJECT, false);
            #ifdef ENABLE_LOOPER
                register_setting(new VarSetting<bool>(
                    "auto_advance_looper", "Project", &this->auto_advance_looper
                ), SL_SCOPE_PROJECT, false);
            #endif

        }

        FLASHMEM void setup_project() {
            loadProjectNumber(this->current_project_number);

            initialise_scene_slots();
            #ifdef ENABLE_LOOPER
            initialise_loop_slots(false);
            #endif
        }

        void setLoadMatrixMappings(bool value = true) {
            this->load_matrix_mappings = value;
        }
        bool isLoadMatrixMappings() {
            return this->load_matrix_mappings;
        }

        void setLoadClockSettings(bool value = true) {
            this->load_clock_settings = value;
        }
        bool isLoadClockSettings() {
            return this->load_clock_settings;
        }
        void setLoadSequencerSettings(bool value = true) {
            this->load_sequencer_settings = value;
        }
        bool isLoadSequencerSettings() {
            return this->load_sequencer_settings;
        }

        void setLoadBehaviourOptions(bool value = true) {
            this->load_behaviour_options = value;
        }
        bool isLoadBehaviourOptions() {
            return this->load_behaviour_options;
        }

        void setLoadParameterInputOptions(bool value = true) {
            this->load_parameter_input_options = value;
        }
        bool isLoadParameterInputOptions() {
            return this->load_parameter_input_options;
        }
        void notify_behaviours_for_project_change(int8_t project_number) {
            behaviour_manager->notify_behaviours_for_project_change(project_number);
        }

        void loadProjectNumber(int number) {
            this->cancel_queued_load();     // it would use the same buffer
            if (this->debug) Serial_printf(F("Project#setProjectNumber(%i)...\n"), number);
            //if (this->current_project_number!=number) {
                this->current_project_number = number;
                if (this->debug) Serial_printf(F("Switched to project number %i\n"), this->current_project_number);
                this->last_load_times = ProjectLoadTimes();
                const AllocCounts allocs_before = alloc_counts_now();
                uint32_t started = micros();
                make_project_folders(number);
                this->last_load_times.folders = micros() - started;

                this->load_project_settings(number);

                started = micros();
                #ifdef ENABLE_LOOPER
                this->initialise_loop_slots();
                #endif
                this->initialise_scene_slots();
                this->last_load_times.slots = micros() - started;

                started = micros();
                this->notify_behaviours_for_project_change(number);
                this->last_load_times.behaviours = micros() - started;
                this->last_load_times.total_allocs = alloc_counts_since(allocs_before);

                this->print_load_times(number);
            //}
        }

        ProjectLoadTimes last_load_times;

        void print_load_times(int number) {
            const ProjectLoadTimes &times = this->last_load_times;
            const uint32_t total = times.folders
                + times.read
                + times.apply
                + times.clips
                + times.slots
                + times.behaviours
                + times.viewer;
            const char *how = "";
            if (!times.buffered) {
                how = " (not buffered: read is inside apply)";
            }
            Serial_printf(
                F("Project %i load (us): folders %u, read %u, apply %u, clips %u, viewer %u, slots %u, behaviours %u, total %u%s\n"),
                number,
                times.folders,
                times.read,
                times.apply,
                times.clips,
                times.viewer,
                times.slots,
                times.behaviours,
                total,
                how
            );
            Serial_printf(
                F("Project %i load allocations (new/in PSRAM/delete): apply %u/%u/%u, clips %u/%u/%u, whole load %u/%u/%u\n"),
                number,
                times.apply_allocs.news,
                times.apply_allocs.news_in_psram,
                times.apply_allocs.deletes,
                times.clips_allocs.news,
                times.clips_allocs.news_in_psram,
                times.clips_allocs.deletes,
                times.total_allocs.news,
                times.total_allocs.news_in_psram,
                times.total_allocs.deletes
            );
        }
        int getProjectNumber() {
            return this->current_project_number;
        }


        ////////////// clocks / sequences
        bool select_scene_number(int sn) {
            Serial_printf(F("select_scene_number %i\n"), sn); Serial_flush();
            selected_scene_number = sn % NUM_SCENE_SLOTS_PER_PROJECT;
            return sn == selected_scene_number;
        }

        bool is_selected_scene_number_empty(int sn) {
            return !scene_slot_has_file[sn];
        }

        int get_selected_scene_number() {
            return this->selected_scene_number;
        }
        int get_loaded_scene_number() {
            return this->loaded_scene_number;
        }
        int get_max_scene_slots() {
            return NUM_SCENE_SLOTS_PER_PROJECT;
        }

        // load and save sequences / clock settings etc
        bool load_selected_scene() {
            return load_scene(selected_scene_number);
        }
        bool save_selected_scene() {
            return save_scene(selected_scene_number);
        }
        bool load_scene(bool debug = false) {
            return load_scene(selected_scene_number, debug);
        }
        bool save_scene() {
            return save_scene(selected_scene_number);
        }
        bool load_specific_scene(int selected_scene_number) {
            return this->load_scene(selected_scene_number);
        }

        bool load_scene(int selected_scene_number, bool debug = false) {
            if (debug) { Serial_printf(F("load for selected_scene_number %i\n"), selected_scene_number); Serial_flush(); }
            uint32_t micros_start = micros();
            bool result = storage::load_scene(current_project_number, selected_scene_number, &storage::current_state, debug);
            if (result)
                loaded_scene_number = selected_scene_number;
            uint32_t micros_end = micros();
            Serial_printf(F("storage::load_scene took %lu microseconds (result: %s).\n"), micros_end - micros_start, result ? "success" : "failure");
            Serial_flush();
            return result;
        }
        bool save_scene(int selected_scene_number, bool debug = false) {
            //this->debug = true;
            if (debug) { Serial_printf(F("save for selected_scene_number %i\n"), selected_scene_number); Serial_flush(); }
            bool result = storage::save_scene(current_project_number, selected_scene_number, &storage::current_state, debug);
            if (result) {
                scene_slot_has_file[selected_scene_number] = true;
                loaded_scene_number = selected_scene_number;
            }
            return result;
        }

        //////// loops/recordings
        #ifdef ENABLE_LOOPER
        bool select_loop_number(int sn) {
            Serial_printf(F("select_loop_number %i\n"), sn);
            selected_loop_number = sn % NUM_LOOP_SLOTS_PER_PROJECT;
            return selected_loop_number == sn;
        }

        bool is_selected_loop_number_empty(int sn) {
            return !loop_slot_has_file[sn];
        }
        void set_loop_slot_has_file(int slot, bool state = true) {
            loop_slot_has_file[slot] = state;
        }
        #endif

        void select_next_scene() {
            selected_scene_number++;
            if (selected_scene_number>=NUM_SCENE_SLOTS_PER_PROJECT)
                selected_scene_number = 0;
        }
        void select_previous_scene() {
            selected_scene_number--;
            if (selected_scene_number < 0) 
                selected_scene_number = NUM_SCENE_SLOTS_PER_PROJECT-1;
        }
        void load_next_scene() {
            loaded_scene_number++;
            if (loaded_scene_number>=NUM_SCENE_SLOTS_PER_PROJECT)
                loaded_scene_number = 0;
            load_scene(loaded_scene_number);
        }
        void load_previous_scene() {
            loaded_scene_number--;
            if (loaded_scene_number < 0)
                loaded_scene_number = NUM_SCENE_SLOTS_PER_PROJECT-1;
            load_scene(loaded_scene_number);
        }

        #ifdef ENABLE_LOOPER
            // load and save sequences / clock settings etc
            bool load_loop(int selected_loop_number) {
                return load_loop(selected_loop_number, &midi_loop_track);
            }
            bool load_loop() {
                return load_loop(this->selected_loop_number, &midi_loop_track);
            }
            bool save_loop() {
                return save_loop(this->selected_loop_number, &midi_loop_track);
            }
            bool save_loop(int selected_loop_number) {
                return this->save_loop(selected_loop_number, &midi_loop_track);
            }

            bool load_specific_loop(int selected_loop_number) {
                return this->load_loop(selected_loop_number);
            }
            bool load_loop(int selected_loop_number, MIDITrack *track) {
                Serial_printf(F("load_loop(): load for selected_loop_number project %i / loop %i\n"), current_project_number, selected_loop_number);
                //bool result = storage::load_scene(selected_loop_number, &storage::current_state);
                bool result = track->load_loop(current_project_number, selected_loop_number);
                if (result)
                    loaded_loop_number = selected_loop_number;
                return result;
            }
            bool save_loop(int selected_loop_number, MIDITrack *track) {
                Serial_printf(F("save for selected_loop_number project %i / loop %i\n"), current_project_number, selected_loop_number);
                //bool result = storage::save_scene(selected_loop_number, &storage::current_state);
                bool result = track->save_loop(current_project_number, selected_loop_number);
                if (result) {
                    if (track->count_events()>0)
                        loop_slot_has_file[selected_loop_number] = true;
                    loaded_loop_number = selected_loop_number;
                }
                return result;
            }

            bool auto_advance_looper = false;
            bool is_auto_advance_looper() {
                return this->auto_advance_looper;
            }
            void set_auto_advance_looper(bool auto_advance_looper) {
                this->auto_advance_looper = auto_advance_looper;
            }
        #endif

        // callbacks so project can respond to events eg on_phrase...
        bool auto_advance_scene = false;
        void on_phrase(int phrase) {
            int slot = phrase % NUM_SCENE_SLOTS_PER_PROJECT;
            Debug_printf(F("Project#on_phrase(%i) called (slot %i)...\n"), phrase, slot);
            if (auto_advance_scene) {
                this->selected_scene_number = slot % NUM_SCENE_SLOTS_PER_PROJECT;
                storage::queue_scene_load(current_project_number, this->selected_scene_number);
            }
            #ifdef ENABLE_LOOPER
                if (auto_advance_looper) {
                    this->selected_loop_number = slot % NUM_LOOP_SLOTS_PER_PROJECT;
                    Serial_printf("on_phrase loading loop_number %i\n", selected_loop_number);
                    this->load_loop(this->selected_loop_number);
                    //Serial.println("done!");
                }
            #endif
            Debug_printf(F("Project#on_phrase(%i) finished (slot %i)!\n"), phrase, slot);
        }
        bool is_auto_advance_scene() {
            return this->auto_advance_scene;
        }
        void set_auto_advance_scene(bool auto_advance_scene) {
            this->auto_advance_scene = auto_advance_scene;
        }


        bool save_project_settings() {
            return this->save_project_settings(this->current_project_number);
        }
        bool save_project_settings(
            int save_to_project_number,
            bool switch_to = true,
            SaveTweaks tweaks = SaveTweaks::TO_PROJECT
        ) {
            #ifdef ENABLE_SD
                tweaks = this->store_tweaks_before_saving(tweaks);
                make_project_folders(save_to_project_number);

                char filename[MAX_FILEPATH] = "";
                snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_SETTINGS_FORMAT, save_to_project_number);
                Serial_printf(F("save_project_settings(%i) writing to `%s`\n"), save_to_project_number, filename);
                // the version this replaces, so `restore project` can bring it back
                const bool keeping_previous = begin_keeping_previous(save_to_project_number);

                // The old file isn't deleted first: saveloadlib writes a new one, then swaps it in.
                // Save entire tree, scoped to SL_SCOPE_PROJECT | SL_SCOPE_ROUTING.
                // SL_SCOPE_ROUTING is included so midi_matrix connection lines are saved;
                // scale/project settings use SL_SCOPE_PROJECT.

                uint32_t micros_start = micros();
                #ifdef ENABLE_SESSION
                    session_clips_saving_project(true);
                #endif
                const bool settings_saved = sl_save_to_file(
                    save_tree,
                    filename,
                    (sl_scope_t)(SL_SCOPE_PROJECT | SL_SCOPE_ROUTING)
                );
                #ifdef ENABLE_SESSION
                    session_clips_saving_project(false);
                #endif
                if (!settings_saved) {
                    Serial_printf(F("Error saving project settings to %s\n"), filename);
                    return false;
                }
                Serial_printf(F("Saved project settings in %lu microseconds.\n"), micros() - micros_start);
                if (keeping_previous) {
                    finish_keeping_previous(save_to_project_number);    // before the clips are written
                }
                project_index.refresh(save_to_project_number);     // its saved date, for the project list
                if (save_to_project_number != this->current_project_number) {
                    // the name goes with the project, replacing that of any project saved over
                    project_index.save_name(
                        save_to_project_number,
                        project_index.name_of(this->current_project_number)
                    );
                }
                #ifdef ENABLE_SESSION
                    session_clips_save(save_to_project_number);
                #endif
                #ifdef SESSION_SCENE_CONTEXTS
                    session_scenes_save(save_to_project_number, tweaks == SaveTweaks::TO_PROJECT);
                #endif

                if (
                    switch_to
                    && save_to_project_number != this->current_project_number
                ) {
                    // saved as a new number: carry on in that project, so its snapshot and loop slots
                    // are the ones shown (a load does the same)
                    this->current_project_number = save_to_project_number;
                    this->loaded_scene_number = -1;
                    this->initialise_scene_slots();
                    #ifdef ENABLE_LOOPER
                        this->initialise_loop_slots();
                    #endif
                }

                update_project_filename(filename);
            #endif
            return true;
        }

        // Everything that isn't kept in a slot: the project as loaded (its settings, lanes, routing,
        // song and clips) to its own number, and the system settings. Snapshots and loops are kept
        // in slots, and saved to those by hand.
        bool save_everything(SaveTweaks tweaks = SaveTweaks::TO_PROJECT) {
            return this->save_everything_to(this->current_project_number, tweaks);
        }

        // How many modulation settings (slots and ranges) have tweaks that are in neither the
        // project nor a playing scene. Main loop only.
        uint16_t unstored_tweak_modulation() {
            #ifdef SESSION_SCENE_CONTEXTS
                return session_scene_tweak_count();
            #else
                return 0;
            #endif
        }

        // How many lanes have tweaks that are in neither their playing clip nor the project.
        // Main loop only.
        uint8_t unstored_tweak_lanes() {
            #ifdef ENABLE_SESSION
                return session_clips_unstored_lane_count();
            #else
                return 0;
            #endif
        }

        // As save_everything(), but to another number, which then becomes the loaded project.
        bool save_everything_to(int project_number, SaveTweaks tweaks = SaveTweaks::TO_PROJECT) {
            bool ok = this->save_project_settings(project_number, true, tweaks);
            #ifdef ENABLE_SD
                if (!storage::save_system_settings())
                    ok = false;
            #endif
            Serial_printf(F("Save everything to project %i: %s\n"), project_number, ok ? "done" : "FAILED");
            return ok;
        }

        // As save_everything(), but to the lowest unused project number, as a new song with a
        // new name; and switch to it. Returns the number saved to, or -1 on failure.
        int save_everything_to_new(SaveTweaks tweaks = SaveTweaks::TO_PROJECT) {
            const int project_number = project_index.lowest_free();
            #ifdef ENABLE_SD
                // the index could be stale or cut short: never overwrite a saved project
                char filename[MAX_FILEPATH];
                snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_SETTINGS_FORMAT, project_number);
                if (SD.exists(filename)) {
                    Serial_printf(F("save_everything_to_new(): %s already exists, not saving\n"), filename);
                    return -1;
                }
            #endif
            if (!this->save_everything_to(project_number, tweaks)) return -1;

            project_index.save_generated_name(project_number);      // not the name it was saved from

            return project_number;
        }

        // What's playing goes back to an empty song: startup settings, no clips, no scene modulation.
        // The project number, its files and its snapshot slots stay as they are, so loading it again
        // brings it back, and saving would replace it with the empty song. Main loop only.
        bool clear_live_project() {
            #ifdef ENABLE_SD
                this->cancel_queued_load();
                if (!project_baseline_captured()) {
                    Serial_println(F("clear_live_project(): no startup baseline, so nothing cleared"));
                    return false;
                }
                const uint32_t started = micros();
                this->reset_live_state(no_project_files);
                this->notify_behaviours_for_project_change(this->current_project_number);
                Serial_printf(F("Cleared to the startup settings in %u us\n"), (unsigned)(micros() - started));
                return true;
            #else
                return false;
            #endif
        }

        // A new empty song: the lowest unused number, with every setting but the SYSTEM ones as it
        // was at startup, and no clips (row 1 is each lane's starting state). Saved straight away,
        // with a new name, so it's in the project list. The loaded project isn't saved first.
        // Returns the new number, or -1.
        int start_new_project() {
            #ifdef ENABLE_SD
                this->cancel_queued_load();
                if (!project_baseline_captured()) {
                    Serial_println(F("start_new_project(): no startup baseline, so no new project"));
                    return -1;
                }
                const int number = project_index.lowest_free();
                char filename[MAX_FILEPATH];
                snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_SETTINGS_FORMAT, number);
                if (SD.exists(filename)) {
                    // the index could be stale or cut short: never overwrite a saved project
                    Serial_printf(F("start_new_project(): %s already exists\n"), filename);
                    return -1;
                }

                const uint32_t started = micros();
                this->current_project_number = number;
                make_project_folders(number);

                this->reset_live_state(number);     // no files for it yet
                #ifdef ENABLE_LOOPER
                    this->initialise_loop_slots();
                #endif
                this->initialise_scene_slots();
                this->notify_behaviours_for_project_change(number);

                const bool saved = this->save_everything_to(number);
                project_index.save_generated_name(number);
                update_project_filename(filename);
                Serial_printf(
                    F("New project %i (%s) started from the startup settings in %u us%s\n"),
                    number,
                    project_index.name_of(number),
                    (unsigned)(micros() - started),
                    saved ? "" : ", but saving it FAILED"
                );
                return number;
            #else
                return -1;
            #endif
        }

        // Another project's settings into this one, without switching to it: the project number,
        // snapshot and loop slots stay this project's. Clips only if with_clips; lanes whose
        // behaviour changes lose their clips anyway (SessionClips::loop). Nothing is saved.
        bool import_project_settings(int from_project, bool with_clips) {
            this->cancel_queued_load();     // it would use the same buffer
            #ifdef ENABLE_SD
                char filename[MAX_FILEPATH] = "";
                snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_SETTINGS_FORMAT, from_project);
                if (!SD.exists(filename)) {
                    // checked first: loading resets the routing before it opens the file
                    Serial_printf(F("Project %i has no saved settings to import\n"), from_project);
                    return false;
                }
                if (
                    with_clips
                    && !project_has_clip_files(from_project)
                ) {
                    // loading clips forgets all of this project's first, so this would only wipe them
                    Serial_printf(F("Project %i has no clips, so this project's clips are kept\n"), from_project);
                    with_clips = false;
                }
            #endif
            return this->load_project_settings(from_project, with_clips);
        }

        #ifdef ENABLE_SD
            // Whether project<N>/clips holds any files
            static bool note_any_file(const char *, bool is_directory, void *context) {
                if (is_directory) {
                    return true;
                }
                *static_cast<bool *>(context) = true;
                return false;   // one is enough
            }

            static bool project_has_clip_files(int project_number) {
                char folder[MAX_FILEPATH];
                snprintf(folder, MAX_FILEPATH, FILEPATH_CLIPS_FOLDER_FORMAT, project_number);
                bool found = false;
                sd_list_folder(folder, note_any_file, &found);
                return found;
            }
        #endif

        #ifdef ENABLE_SD
            // The first half of loading a project's settings: project.txt into project_load_buffer.
            // Only reads; nothing live changes. Sets last_load_times.read and .buffered.
            void read_project_settings(int project_number, size_t &length) {
                char filename[MAX_FILEPATH] = "";
                snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_SETTINGS_FORMAT, project_number);
                const uint32_t started = micros();
                length = 0;
                this->last_load_times.buffered = sl_read_file_into_buffer(
                    filename,
                    project_load_buffer,
                    PROJECT_LOAD_BUFFER_SIZE,
                    length
                );
                this->last_load_times.read = micros() - started;
            }

            // The second half: applies what read_project_settings() read (or, if it didn't fit the
            // buffer, loads the file the old way). Resets the routing first if routing is loaded.
            // Sets last_load_times.apply and .apply_allocs.
            bool apply_project_settings(int project_number, size_t length) {
                sl_scope_t load_scope = SL_SCOPE_PROJECT;
                if (this->load_matrix_mappings) {
                    midi_matrix_manager->reset_matrix();  // disconnect before applying routing from file
                    load_scope = (sl_scope_t)(SL_SCOPE_PROJECT | SL_SCOPE_ROUTING);
                }

                const uint32_t started = micros();
                const AllocCounts apply_allocs_before = alloc_counts_now();
                bool loaded_ok = false;
                if (this->last_load_times.buffered) {
                    loaded_ok = sl_load_from_buffer_into(SL_ROOT, project_load_buffer, length, load_scope);
                } else {
                    // missing, too big for the buffer or read short: load it the old way
                    char filename[MAX_FILEPATH] = "";
                    snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_SETTINGS_FORMAT, project_number);
                    loaded_ok = sl_load_from_file(filename, load_scope);
                }
                this->last_load_times.apply = micros() - started;
                this->last_load_times.apply_allocs = alloc_counts_since(apply_allocs_before);

                if (!loaded_ok) {
                    Serial_printf(F("Failed to load project settings for project %i (missing or unreadable).\n"), project_number);
                }
                return loaded_ok;
            }
        #endif

        // ---- loading a project at the next phrase ----
        // Queuing does everything that only reads (project.txt into RAM, which slots have files,
        // and the clips, one per main-loop pass), while the current project keeps playing. Near the
        // end of the phrase the clock interrupt raises a flag, and the main loop switches: applies
        // the settings, swaps the clips in and launches row 1. If the transport isn't playing,
        // queuing loads straight away.

        int get_queued_project() {
            return this->queued_project;
        }
        bool is_load_queued() {
            return this->queued_project >= 0;
        }

        // Returns true if queued, false if it loaded straight away (transport stopped) or failed.
        bool queue_project_load(int number) {
            this->cancel_queued_load();
            if (!playing) {
                this->loadProjectNumber(number);
                return false;
            }
            #ifdef ENABLE_SD
                if (SL_ROOT == nullptr) {
                    return false;
                }
                this->last_load_times = ProjectLoadTimes();
                uint32_t started = micros();
                make_project_folders(number);
                this->last_load_times.folders = micros() - started;

                this->read_project_settings(number, this->queued_length);

                started = micros();
                char folder[MAX_FILEPATH];
                snprintf(folder, MAX_FILEPATH, FILEPATH_SCENE_FOLDER_FORMAT, number);
                find_numbered_files(folder, "sequence", ".txt", this->queued_scene_slots, NUM_SCENE_SLOTS_PER_PROJECT);
                #ifdef ENABLE_LOOPER
                    snprintf(folder, MAX_FILEPATH, FILEPATH_LOOP_FOLDER_FORMAT, number);
                    find_numbered_files(folder, "loop", ".txt", this->queued_loop_slots, NUM_LOOP_SLOTS_PER_PROJECT);
                #endif
                this->last_load_times.slots = micros() - started;
            #endif

            #ifdef ENABLE_SESSION
                session_clips_stage_begin(number);
            #endif

            this->queued_switch_due = false;
            this->queued_project = number;
            Serial_printf(F("Project %i queued: it loads at the next phrase\n"), number);
            return true;
        }

        void cancel_queued_load() {
            if (this->queued_project < 0) {
                return;
            }
            #ifdef ENABLE_SESSION
                session_clips_stage_cancel();
            #endif
            Serial_printf(F("Queued load of project %i cancelled\n"), this->queued_project);
            this->queued_project = -1;
            this->queued_switch_due = false;
        }

        // From the clock interrupt, every tick that is PROJECT_SWITCH_TICKS_EARLY before a phrase
        // starts. Only raises a flag: the switch happens in the main loop.
        void on_phrase_ending_tick() {
            if (
                this->queued_project < 0
                || this->queued_switch_due
            ) {
                return;
            }
            this->queued_switch_flagged_at = micros();
            this->queued_switch_due = true;
        }

        // Main loop, every pass: prepares one more clip, or switches when it's time.
        void loop_queued_load() {
            if (this->viewer_refresh_project >= 0) {
                // left until after the switch: the viewer reads the file again
                #ifdef ENABLE_SD
                    char filename[MAX_FILEPATH] = "";
                    snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_SETTINGS_FORMAT, this->viewer_refresh_project);
                    update_project_filename(filename);
                #endif
                this->viewer_refresh_project = -1;
            }

            if (this->queued_project < 0) {
                return;
            }
            if (
                this->queued_switch_due
                || !playing
            ) {
                this->switch_to_queued_project();
                return;
            }
            #ifdef ENABLE_SESSION
                if (session_clips_staging()) {
                    session_clips_stage_step();
                }
            #endif
        }

    private:
        // Puts tweaks where they were asked to go, before the files are written. Returns what's left
        // to do for modulation: TO_PROJECT if the project still has to take the tweaks.
        SaveTweaks store_tweaks_before_saving(SaveTweaks tweaks) {
            if (tweaks == SaveTweaks::LEAVE_OUT)
                return tweaks;
            #ifdef ENABLE_SESSION
                uint8_t lanes = 0;
                if (tweaks == SaveTweaks::STORE)
                    lanes = session_clips_store_unstored();
                else
                    lanes = session_clips_unstored_to_project();
                if (lanes > 0)
                    Serial_printf(F("Kept the tweaks on %u lanes\n"), (unsigned)lanes);
            #endif
            #ifdef SESSION_SCENE_CONTEXTS
                if (
                    tweaks == SaveTweaks::STORE
                    && this->unstored_tweak_modulation() > 0
                    && !session_scene_store(session_scene_applied())
                ) {
                    Serial_println(F("Couldn't store the modulation tweaks in the scene, so the project keeps them"));
                    return SaveTweaks::TO_PROJECT;
                }
            #endif
            return tweaks;
        }

        #ifdef ENABLE_SD
            static constexpr int no_project_files = -1;     // a project number that never has files

            // Every setting but the SYSTEM ones as it was at startup, then the clips and scene
            // modulation of files_from, which should have none: that empties them, and row 1 becomes
            // each lane's starting state. Routing is left alone if projects don't load it.
            void reset_live_state(int files_from) {
                sl_scope_t scope = (sl_scope_t)(PROJECT_BASELINE_SCOPE & ~SL_SCOPE_ROUTING);
                if (this->load_matrix_mappings) {
                    midi_matrix_manager->reset_matrix();
                    scope = PROJECT_BASELINE_SCOPE;
                }
                apply_project_baseline(scope);

                #ifdef ENABLE_SESSION
                    session_clips_load(files_from);
                #endif
                #ifdef SESSION_SCENE_CONTEXTS
                    session_scenes_load(files_from);
                #endif
            }
        #endif

        volatile int queued_project = -1;   // -1: nothing queued (the clock interrupt reads it)
        volatile bool queued_switch_due = false;
        volatile uint32_t queued_switch_flagged_at = 0;
        size_t queued_length = 0;
        bool queued_scene_slots[NUM_SCENE_SLOTS_PER_PROJECT] = {};
        #ifdef ENABLE_LOOPER
            bool queued_loop_slots[NUM_LOOP_SLOTS_PER_PROJECT] = {};
        #endif
        int viewer_refresh_project = -1;

        // The switch itself: only things that can't be done ahead. Reads nothing from the SD card.
        void switch_to_queued_project() {
            const int number = this->queued_project;
            const bool on_phrase = this->queued_switch_due;
            const uint32_t flagged_at = this->queued_switch_flagged_at;
            const uint32_t switch_started = micros();
            const AllocCounts allocs_before = alloc_counts_now();

            this->queued_project = -1;
            this->queued_switch_due = false;
            this->current_project_number = number;

            bool loaded_ok = true;
            #ifdef ENABLE_SD
                loaded_ok = this->apply_project_settings(number, this->queued_length);
            #endif

            uint32_t started = micros();
            #ifdef ENABLE_SESSION
                // in the same pass as the settings: loop() would clear clips whose lane changed behaviour
                if (loaded_ok) {
                    session_clips_stage_commit();
                } else {
                    session_clips_stage_cancel();
                }
            #endif
            #ifdef SESSION_SCENE_CONTEXTS
                // read now, not ahead: counted in the clips' time, so watch the margin
                if (loaded_ok) {
                    session_scenes_load(number);
                }
            #endif
            this->last_load_times.clips = micros() - started;
            {
                char what[24];
                snprintf(what, sizeof(what), "project %i", number);
                legacy_names_loaded(what);
            }

            started = micros();
            memcpy(this->scene_slot_has_file, this->queued_scene_slots, sizeof(this->scene_slot_has_file));
            #ifdef ENABLE_LOOPER
                memcpy(this->loop_slot_has_file, this->queued_loop_slots, sizeof(this->loop_slot_has_file));
            #endif
            this->notify_behaviours_for_project_change(number);
            this->last_load_times.behaviours = micros() - started;

            const uint32_t switch_took = micros() - switch_started;
            this->last_load_times.total_allocs = alloc_counts_since(allocs_before);
            this->viewer_refresh_project = number;

            this->print_load_times(number);
            #ifdef ENABLE_SD
                print_found_slots("Snapshot", this->scene_slot_has_file, NUM_SCENE_SLOTS_PER_PROJECT);
            #endif
            if (!on_phrase) {
                Serial_printf(F("Project %i switched in %u us (transport stopped, so straight away)\n"), number, (unsigned)switch_took);
                return;
            }
            // when the next phrase's first tick was due, from when the flag was raised
            const int32_t margin = (int32_t)(micros_per_tick * PROJECT_SWITCH_TICKS_EARLY)
                - (int32_t)(micros() - flagged_at);
            if (margin >= 0) {
                Serial_printf(
                    F("Project %i switched at the phrase in %u us, %i us before the downbeat\n"),
                    number,
                    (unsigned)switch_took,
                    (int)margin
                );
            } else {
                Serial_printf(
                    F("Project %i switched at the phrase in %u us: LATE, %i us after the downbeat\n"),
                    number,
                    (unsigned)switch_took,
                    (int)-margin
                );
            }
        }

    public:
        // Puts a project's settings (and clips) into the live state. Doesn't switch projects:
        // loadProjectNumber() does that, and import_project_settings() uses this without switching.
        bool load_project_settings(int project_number, bool with_clips = true) {
            #ifdef ENABLE_SD

            // During early startup, setup_project() may run before saveloadlib
            // has a registered root. In that case, skip loading so we don't
            // reset routing and then silently drop all lines.
            if (SL_ROOT == nullptr) {
                Serial_printf(F("load_project_settings(%i): saveload root not ready yet, deferring load.\n"), project_number);
                return false;
            }

            char filename[MAX_FILEPATH] = "";
            snprintf(filename, MAX_FILEPATH, FILEPATH_PROJECT_SETTINGS_FORMAT, project_number);
            Serial_printf(F("load_project_settings(%i) opening %s\n"), project_number, filename);

            size_t length = 0;
            this->read_project_settings(project_number, length);
            const bool loaded_ok = this->apply_project_settings(project_number, length);

            uint32_t started = 0;
            #ifdef ENABLE_SESSION
                if (
                    loaded_ok
                    && with_clips
                ) {
                    started = micros();
                    const AllocCounts clips_allocs_before = alloc_counts_now();
                    session_clips_load(project_number);     // after the lanes, which came with the settings
                    this->last_load_times.clips = micros() - started;
                    this->last_load_times.clips_allocs = alloc_counts_since(clips_allocs_before);
                }
            #else
                (void)with_clips;
            #endif
            #ifdef SESSION_SCENE_CONTEXTS
                // modulation is a setting: it comes with the settings, clips or not
                if (loaded_ok) {
                    session_scenes_load(project_number);
                }
            #endif

            {
                char what[24];
                snprintf(what, sizeof(what), "project %i", project_number);
                legacy_names_loaded(what);
            }

            if (project_number == this->current_project_number) {
                // an import leaves this project's file showing.
                // The viewer reads the file again, so this is timed too.
                started = micros();
                update_project_filename(filename);
                this->last_load_times.viewer = micros() - started;
            }
            #endif

            #ifdef ENABLE_SD
            return loaded_ok;
            #else
            return true;
            #endif
        }
};

extern Project *project;

// for use by the Menu
void save_project_settings();