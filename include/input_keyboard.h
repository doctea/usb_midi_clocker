#pragma once

// todo: refacotr this + input_ali_controller to use a common base class
// todo: make easier to configure controls?

#include "Config.h"
#include "storage.h"
#include <util/atomic.h>
#include "project.h"
#include "interfaces/interfaces.h"

#ifdef ENABLE_TYPING_KEYBOARD
    #include "USBHost_t36.h"

    #ifdef ENABLE_SCREEN
        void toggle_autoadvance(bool on = false);
        void toggle_recall(bool on = false);
        #include "screenshot.h"
        #include "mymenu.h"
        #include "midi/midi_mapper_matrix_manager.h"
        extern DisplayTranslator_Configured *display_translator;
    #endif

    bool debug_stress_scene_load = false;

    #ifdef ENABLE_SCREEN
        #include "menu.h"
    #endif

    #define KEYREPEAT      200   // ms to repeat when a key is held

    // todo: convert to using raw keycodes, since these fuck up when modifiers are held
    #define KEYD_TAB       9
    #define KEYD_ENTER     10
    #define KEYD_ESC       27
    #define KEYD_HASH      92
    #define KEYD_BACKSPACE 127

    // Queue codes for menu-panel gestures, so press/release reach the menu in order.
    // A release is queued as (key | KEY_RELEASED_FLAG); Back's long press as KEYD_MENU_BACK_LONG.
    #define KEY_RELEASED_FLAG    0x40000
    #define KEYD_MENU_BACK_LONG  0x40001

    #define MOD_LCTRL      1
    #define MOD_LSHIFT     2
    #define MOD_LALT       4
    #define MOD_WINDOWS    8
    #define MOD_RCTRL      16
    #define MOD_RSHIFT     32
    #define MOD_RALT       64

    extern USBHost Usb;
    extern bool debug_flag;
      
    KeyboardController keyboard1(Usb);
    // need these with more recent versions of the USBHost_t36 library, otherwise keyboard doesn't get detected!
    USBHIDParser hid1(Usb);
    USBHIDParser hid2(Usb);

    #include "queue.h"

    struct keypress_t {
        int key = 0;
        byte modifiers = 0;
    };

    Queue<keypress_t, 10> *keyboard_queue = new Queue<keypress_t, 10> ();

    // for avoiding re-entrant interrupts
    volatile bool already_pressing = false;

    // for handling keyrepeat
    keypress_t currently_held;
    volatile bool held = false;
    uint32_t last_retriggered = 0;

    #ifdef ENABLE_SCREEN
        #include "menu_button_hold.h"
        // Back keys behave like the panel's Back button: short press on release, long press
        // (QuickJump) once while held.
        MenuBackHoldTracker keyboard_back;
    #endif
    static bool is_menu_back_key(int key) {
        return key == KEYD_BACKSPACE || key == KEYD_ESC || key == KEYD_LEFT;
    }
    // encoder-push equivalents: press and release are both delivered (hold+turn gestures)
    static bool is_menu_push_key(int key) {
        return key == KEYD_ENTER || key == KEYD_RIGHT;
    }

    void OnPress(int key) {
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
            if (already_pressing) return;
            already_pressing = true;

            // there is some stuff that we want to do (reboot, enable debug mode, reset serial monitor) even if
            // the main loop has crashed
            switch(key) {
                /*case KEY_ESC             :  // ESCAPE
                    while(menu->is_opened())
                        menu->button_back();
                    break;*/
                case 'D'    :
                    debug_flag = true;
                    break;
                case 'd'    :
                    debug_flag = false;
                    break;
                // debug
                case 'c': case 'C'    : 
                    dump_crashreport_log();
                    if (key=='C')
                        clear_crashreport_log();
                    break;
                case 'Z'    :
                    Serial.clear();
                    Serial.clearWriteError();
                    Serial.end();
                    Serial.begin(115200);
                    Serial.setTimeout(0);
                    Serial_println(F("---restarted serial---"));
                    break;
                case KEYD_DELETE    :   // ctrl+alt+delete to reset Teensy
                    {
                        int modifiers = keyboard1.getModifiers();
                        if (modifiers==(MOD_LCTRL+MOD_LALT+MOD_LSHIFT)) {
                            Serial_println("running a loop() manually because ctrl+alt+lshift+delete");
                            loop();
                            break;
                        }                    
                        if (modifiers==(MOD_LCTRL+MOD_LALT) || modifiers==(MOD_RCTRL+MOD_RALT)) {
                            reset_teensy();  
                            break;
                        }
                    }
                default:
                    #ifdef ENABLE_SCREEN
                        if (is_menu_back_key(key)) {
                            // acted on at release (short) or while held (long)
                            keyboard_back.press(millis());
                            held = false;
                            break;
                        }
                    #endif
                    //Serial.println("received key?");
                    keyboard_queue->push({key, keyboard1.getModifiers()});

                    // auto-repeat only for the turn keys / ordinary keys, never for
                    // the panel buttons (the hardware buttons don't repeat)
                    if (!is_menu_push_key(key) && key != KEYD_HASH) {
                        currently_held.key = key;
                        currently_held.modifiers = keyboard1.getModifiers();
                        held = true;
                        last_retriggered = millis();
                    } else {
                        held = false;
                    }
                    break;
            }

            already_pressing = false;
        }
    }

    /*void OnRawPress(uint8_t keycode) {
        Serial.printf("OnRawPress with keycode %i (%c), modifiers %i\n", keycode, keycode, keyboard1.getModifiers());
    }*/

    void OnRelease(int key) {
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
            held = false;
            #ifdef ENABLE_SCREEN
                if (is_menu_push_key(key)) {
                    keyboard_queue->push({KEYD_ENTER | KEY_RELEASED_FLAG, keyboard1.getModifiers()});
                } else if (is_menu_back_key(key)) {
                    const MenuBackHoldTracker::Release release = keyboard_back.release(millis());
                    if (release == MenuBackHoldTracker::RELEASE_SHORT)
                        keyboard_queue->push({KEYD_BACKSPACE, keyboard1.getModifiers()});
                    else if (release == MenuBackHoldTracker::RELEASE_LONG)
                        keyboard_queue->push({KEYD_MENU_BACK_LONG, keyboard1.getModifiers()});
                }
            #endif
        }
    }

    /*void OnRawPress(uint8_t keycode) {
        Serial.printf("OnRawPress: %02x\n", keycode);
    }*/

    void process_key(int key, int modifiers) {
        //int modifiers = keyboard1.getModifiers();
        //bool irqs_enabled = __irq_enabled();
        //__disable_irq();
        switch(key) {
            /*case KEY_ESC             :  // ESCAPE
                while(menu->is_opened())
                    menu->button_back();
                break;*/
            #ifdef ENABLE_SCREEN
            case KEYD_UP        : Serial_println(F("UP"));             menu->knob_left(); break;
            case KEYD_DOWN      : Serial_println(F("DN"));             menu->knob_right(); break;
            case KEYD_ESC       :
            case KEYD_LEFT      : 
            case KEYD_BACKSPACE : Serial_println(F("LEFT"));           menu->button_back(); break;
            case KEYD_RIGHT     : Serial_println(F("RIGHT"));
            case KEYD_ENTER     : Serial_println(F("selecting"));      menu->button_select(); break;
            case KEYD_ENTER | KEY_RELEASED_FLAG : menu->button_select_released(); break;
            case KEYD_MENU_BACK_LONG : Serial_println(F("back held"));  menu->button_back_hold(); break;
            case KEYD_HASH      : Serial_println(F("right-button"));   menu->button_right(); break;
            case KEYD_TAB       :
                // switch menu page
                if (modifiers & MOD_LSHIFT || modifiers & MOD_RSHIFT) {
                    // go backwards
                    menu->select_previous_page();
                } else {
                    // go forwards
                    menu->select_next_page();
                }
                break;
            #endif
            case 'T':
                debug_stress_scene_load = true;
                break;
            case 't':
                debug_stress_scene_load = false;
                break;
            case '-':
                menu->quickjump_button_pressed();
                Serial_println(F("------------------------")); break;
            case 'p': case 'P':
                Serial_println(F("MIDI (p)ANIC AT THE DISCO"));
                if (key=='P')   // hard panic
                    midi_matrix_manager->stop_all_notes_force();
                else
                    midi_matrix_manager->stop_all_notes();
                gate_manager->stop_all_gates();
                break;
            #ifdef ENABLE_SCREEN
            case 'A': case 'a':
                Serial_println(F("Toggling (a)uto-advances"));
                toggle_autoadvance(key=='A');
                break;
            case 'Q': case 'q':
                Serial_println(F("Toggling Re(q)all"));
                toggle_recall(key=='Q');
                break;
            #endif
            case 'r'            : 
                Serial_println(F("Setting (r)estart_on_next_bar"));
                set_restart_on_next_bar(true); 
                break;
            // take screenshot
            #if defined(ENABLE_SCREEN) && defined(ENABLE_SD) && defined(ENABLE_SCREENSHOT)
            case ' '            :
                Serial_println(F("Taking screenshot!"));
                save_screenshot(display_translator);
                break;
            #endif
            // load/save/move selected scene
            case 'L'            : 
                Serial_println(F("(L)oad selected scene"));
                project->load_selected_scene();
                Serial_println(F("Finished loading selected scene"));
                break;
            case 'S'            :
                Serial_println(F("(S)ave scener!"));
                project->save_selected_scene();
                break;
            case 'J'            :
                Serial_println(F("==== Loading previous scene.."));
                //input_keyboard.queue_load_previous_scene();
                project->load_previous_scene();
                Serial_println(F("==== Loaded previous scene!"));
                break;
            case ':'            :
                Serial_println(F("==== Loading next scene")); Serial_flush();
                //input_keyboard.queue_load_next_scene();
                project->load_next_scene();
                Serial_println(F("==== Loaded next scene!")); Serial_flush();
                break;
            case 'j'            :
                //Serial_println(F("Select previous scene"));
                project->select_previous_scene();
                break;
            case ';'            :
                //Serial_println(F("Select next scene"));
                project->select_next_scene();
                break;
            // change project number
            case 49 ... 57      :
                {
                    int adjust = 49;
                    if (modifiers & 4) {
                        adjust = 49 - 9;
                        modifiers &= ~MOD_LALT;
                    }
                    if (modifiers==0) {
                        Serial_printf(F("%i pressed -- loading project %i!\n"), key, key - adjust);
                        //input_keyboard.queue_setProjectNumber(key - adjust);
                        project->setProjectNumber(key - adjust);
                    } else {
                        Serial_printf(F("Ignoring %i with modifiers %i\n"), key, modifiers);
                    }
                }
                break;
            default:
                Serial_printf(F("received unhandled OnPress(%i/%c) with modifier %i!\n"), key, key, modifiers);
                break;
        }
        //if (irqs_enabled) __enable_irq();
    }

    void process_key_buffer() {
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
            #ifdef ENABLE_SCREEN
                if (keyboard_back.poll(millis()))
                    keyboard_queue->push({KEYD_MENU_BACK_LONG, keyboard1.getModifiers()});
            #endif
            while (keyboard_queue->isReady()) { // was if
                keypress_t *current = keyboard_queue->pop();
                process_key(current->key, current->modifiers);       
            }
            if (held && millis() - last_retriggered>KEYREPEAT) {
                keyboard_queue->push(currently_held);
                last_retriggered = millis();
            }
        }
    }

    #ifndef GDB_DEBUG
    FLASHMEM 
    #endif
    void setup_typing_keyboard() {
        keyboard1.attachPress(OnPress);
        //keyboard1.attachRawPress(OnRawPress);
        keyboard1.attachRelease(OnRelease);
    }
#endif