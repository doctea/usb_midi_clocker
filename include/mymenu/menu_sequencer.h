#include "Config.h"

#ifdef ENABLE_SEQUENCER

void setup_menu_sequencer();

#include "mymenu/menu_slotcontroller.h"

#include "storage.h"
#include "project.h"
#include "load_report.h"
extern Menu *menu;
//extern Project project;
class SequencerStatus : public SlotController {
    //int ui_selected_sequence_number = 0;
    public: 
        SequencerStatus(const char *label) : SlotController(label) {};

        virtual int get_max_slots() override {
            return NUM_SCENE_SLOTS_PER_PROJECT;
        };
        virtual int get_loaded_slot() override {
            return project->loaded_scene_number;
        };
        virtual int get_selected_slot() override {
            return project->selected_scene_number;
        };
        virtual bool is_slot_empty(int i) override {
            return project->is_selected_scene_number_empty(i);
        };
        virtual bool move_to_slot_number(int i) override {
            return project->select_scene_number(i);
        };
        virtual bool load_slot_number(int i) override {
            return project->load_scene(i);
        };
        virtual bool save_to_slot_number(int i) override {
            return project->save_scene(i);
        };

        // "Loaded 3, 12 skipped", "Load 3: 2 failed", "Load 3: busy"...
        virtual void format_load_message(int slot, bool, char *message, size_t size, uint16_t &colour) override {
            last_load_report.format_message(slot, message, size);
            switch (last_load_report.outcome()) {
                case LoadOutcome::LOADED:
                    colour = GREEN;
                    break;
                case LoadOutcome::SKIPPED_SOME:
                case LoadOutcome::BUSY:
                    colour = YELLOW;
                    break;
                case LoadOutcome::FAILED:
                    colour = RED;
                    break;
            }
        }
};

#endif