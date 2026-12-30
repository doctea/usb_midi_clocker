#ifndef MENU_SLOTCONTROLLER__INCLUDED
#define MENU_SLOTCONTROLLER__INCLUDED

#include "Config.h"

#include "mymenu.h"

extern Menu *menu;
//template<class TargetObject>
class SlotController : public MenuItem {
    int ui_selected_number = 0;
    /*using SelectCallback =      bool(*TargetClass::*)(int);
    using SlotEmptyCallback =   bool(TargetClass::*a)(int);
    using LoadButtonCallback =  bool(TargetClass::*a)();
    using SaveButtonCallback =  bool(TargetClass::*a)();
    using GetterCallback =      int(TargetClass::*a)(void);
    */
    public:
        SlotController(const char *label) : MenuItem(label) {};

        virtual int get_max_slots() = 0;
        virtual int get_loaded_slot() = 0;
        virtual int get_selected_slot() = 0;
        virtual bool is_slot_empty(int) = 0;
        virtual bool move_to_slot_number(int) = 0;
        virtual bool load_slot_number(int) = 0;
        virtual bool save_to_slot_number(int) = 0;

        // The message shown after a load, and its colour. Override to say more than
        // "Loaded 3" or "Error loading 3".
        virtual void format_load_message(int slot, bool success, char *message, size_t size, uint16_t &colour) {
            if (success) {
                snprintf(message, size, "Loaded %i", this->get_loaded_slot());
                colour = GREEN;
            } else {
                snprintf(message, size, "Error loading %i", slot);
                colour = RED;
            }
        }

        virtual int display(Coord pos, bool selected, bool opened) override {
            tft->setCursor(pos.x,pos.y);
            //colours(selected);
            header(label, pos, selected, opened);
            int x = pos.x, y = tft->getCursorY(); //.y;

            const unsigned int max_slots = this->get_max_slots(); //this->target->*get_max_callback();
            const int loaded_slot = this->get_loaded_slot(); //this->target->*getter_callback();

            unsigned int button_size = 13;   // odd number to avoid triggering https://github.com/PaulStoffregen/ST7735_t3/issues/30
            x = 2;
            y++;
            #define ROUNDED yes
            for (unsigned int i = 0 ; i < max_slots ; i++) {
                uint16_t colour = (loaded_slot==(int)i) ? GREEN :    // if currently loaded 
                                  (ui_selected_number==(int)i) ? YELLOW :   // if selected
                                                                BLUE;        

                if (((int)i)==ui_selected_number) {
                    #ifdef ROUNDED
                        tft->drawRoundRect(x-1, y-1, button_size+2, button_size+2, 1, C_WHITE);
                    #else
                        tft->drawRect(x-1, y-1, button_size+2, button_size+2, ST77XX_WHITE);
                    #endif
                } else {
                    #ifdef ROUNDED
                        tft->fillRoundRect(x-1, y-1, button_size+2, button_size+2, 1, BLACK);
                    #else  
                        tft->fillRect(x-1, y-1, button_size+2, button_size+2, ST77XX_BLACK);
                    #endif
                }
                //if (project.is_selected_scene_number_empty(i)) {
                if (this->is_slot_empty(i)) { //this->target->*is_slot_empty_callback(i)) {
                    #ifdef ROUNDED
                        tft->drawRect(x, y, button_size, button_size, colour);
                    #else  
                        tft->drawRoundRect(x, y, button_size, button_size, 3, col);
                    #endif
                } else {
                    #ifdef ROUNDED
                        tft->fillRect(x, y, button_size, button_size, colour);
                    #else  
                        tft.fillRoundRect(x, y, button_size, button_size, 3, col);
                    #endif
                }
                if(this->get_selected_slot()==(int)i) {
                    tft->fillRect(x+(button_size/2), y+(button_size/2), 1+button_size/2, 1+button_size/2, ORANGE);
                }
                x += button_size + 2;
            }
            y += button_size + 4;
            return y; //tft.getCursorY() + 8;
        }

        virtual bool knob_left() override {
            ui_selected_number--;
            if (ui_selected_number < 0)
                ui_selected_number = this->get_max_slots()-1;
            //project.select_scene_number(ui_selected_number);
            this->move_to_slot_number(ui_selected_number);
            return true;
        }

        virtual bool knob_right() override {
            ui_selected_number++;
            if (ui_selected_number >= this->get_max_slots())
                ui_selected_number = 0;
            //project.select_scene_number(ui_selected_number);
            this->move_to_slot_number(ui_selected_number);
            return true;
        }

        // load
        virtual bool button_select() override {
            //project.select_scene_number(ui_selected_number);
            //this->target->*move_to_slot_callback(ui_selected_number);
            //this->select_slot_number(ui_selected_number);
            //bool success = project.load_scene(); //selected_scene_number);
            //bool success = this->target->*select_callback(ui_selected_number);
            bool success = this->load_slot_number(ui_selected_number);
            char msg[MENU_MESSAGE_MAX + 1] = "";
            uint16_t colour = C_WHITE;
            this->format_load_message(ui_selected_number, success, msg, sizeof(msg), colour);
            menu->set_message_colour(colour);
            menu->set_last_message(msg);

            return flags.go_back_on_select;
        }

        // save 
        virtual bool button_right() override {
            //project.select_scene_number(ui_selected_number);
            //this->target->*move_to_slot_callback(ui_selected_number);
            //bool success = project.save_scene(ui_selected_number); //, &mpk49_loop_track);
            this->move_to_slot_number(ui_selected_number);
            bool success = this->save_to_slot_number(ui_selected_number); //this->target->*right_button_callback(ui_selected_number);
            uint8_t max_length = tft->get_c_max();
            if (success) {
                //loaded_scene_number = ui_selected_number;
                char msg[max_length];	// snprintf fills it (clang can't initialise a variable-length array)
                snprintf(msg, max_length, "Saved %i", this->get_loaded_slot()); //->target->*getter_callback()); //project.loaded_scene_number);
                menu->set_message_colour(GREEN);
                menu->set_last_message(msg);
            } else {
                char msg[max_length];	// snprintf fills it (clang can't initialise a variable-length array)
                snprintf(msg, max_length, "Error saving %i", ui_selected_number);
                menu->set_message_colour(RED);
                menu->set_last_message(msg);
            }

            return true;
        }
};

#endif 