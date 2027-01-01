#pragma once

// todo: refactor this + input_ali_controller to use a common base class
// todo: make easier to configure controls?

// todo: something nicer where keys are abstracted from the triggered events
// todo: ability to have multiple keyboards connected and to detect when one is the 'ali controller'
// todo: control the RGB light to indicate modes?

#include "Config.h"
#include "storage.h"
#include <util/atomic.h>

#include "project.h"

#include "interfaces/interfaces.h"

#include "taptempo.h"

#ifdef ENABLE_CONTROLLER_KEYBOARD
    #include "USBHost_t36.h"
    #include "menu_button_hold.h"

    #ifdef ENABLE_SCREEN
        void toggle_autoadvance(bool on = false);
        // void toggle_recall(bool on = false);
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

    // codez for https://www.aliexpress.com/item/1005006353228764.html
    #define KNOB_SMALL_1_EXTRA_CODE_CLICK 0xe2
    #define KNOB_SMALL_1_EXTRA_CODE_LEFT  0xea
    #define KNOB_SMALL_1_EXTRA_CODE_RIGHT 0xe9
    //
    #define KNOB_SMALL_2_CLICK  0x0035
    #define KNOB_SMALL_2_LEFT   0x0034
    #define KNOB_SMALL_2_RIGHT  0x0036
    //
    #define KNOB_BIG_CLICK  0x0038
    #define KNOB_BIG_LEFT   0x0037
    #define KNOB_BIG_RIGHT  0x0039

    #define KEYPAD_A_1      'a'
    #define KEYPAD_A_2      'b'
    #define KEYPAD_A_3      'c'
    #define KEYPAD_A_4      'd'
    #define KEYPAD_B_1      'e'
    #define KEYPAD_B_2      'f'
    #define KEYPAD_B_3      'g'
    #define KEYPAD_B_4      'h'
    #define KEYPAD_C_1      'i'
    #define KEYPAD_C_2      'j'
    #define KEYPAD_C_3      'k'
    #define KEYPAD_C_4      'l'

    extern USBHost Usb;
    extern bool debug_flag;
      
    KeyboardController keyboard1(Usb);
    MouseController mouse1(Usb);
    // need these with more recent versions of the USBHost_t36 library, otherwise keyboard doesn't get detected!
    USBHIDParser hid1(Usb);
    USBHIDParser hid2(Usb);
    USBHIDParser hid3(Usb);
    USBHIDParser hid4(Usb);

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

    // Back (C4) behaves like the panel's Back button: short press acts on release, a long
    // press (QuickJump) fires once while held.  The knob click is the encoder push: its
    // press and release are both delivered so hold+turn gestures work.
    MenuBackHoldTracker ali_back;
    bool ali_push_down[2] = {};     // [0] small knob click, [1] big knob click

    constexpr uint32_t ALI_BUTTON_DEBOUNCE_MILLIS = 30;

    // debounce state per physical button; -1 = not debounced
    int ali_button_index(int key) {
        if (key >= KEYPAD_A_1 && key <= KEYPAD_C_4 && key != KEYPAD_C_1) return key - KEYPAD_A_1;
        if (key == KNOB_SMALL_2_CLICK) return 12;
        if (key == KNOB_BIG_CLICK) return 13;
        return -1;
    }
    uint32_t ali_last_pressed_at[14] = {};
    bool ali_pressed_before[14] = {};

    bool ali_button_press_is_bounce(int key, uint32_t now) {
        const int index = ali_button_index(key);
        if (index < 0) return false;
        if (ali_pressed_before[index] && now - ali_last_pressed_at[index] < ALI_BUTTON_DEBOUNCE_MILLIS) {
            return true;
        }
        ali_last_pressed_at[index] = now;
        ali_pressed_before[index] = true;
        return false;
    }
    // The keypad also bounces on release: ignore a release inside the accepted press's
    // debounce window, otherwise a bounce would end a hold the moment it started.
    bool ali_button_release_is_bounce(int key, uint32_t now) {
        const int index = ali_button_index(key);
        return index >= 0 && ali_pressed_before[index] && now - ali_last_pressed_at[index] < ALI_BUTTON_DEBOUNCE_MILLIS;
    }

    void ali_release_push(int key) {
        bool &down = ali_push_down[key == KNOB_BIG_CLICK ? 1 : 0];
        if (!down) return;
        down = false;
        keyboard_queue->push({KEYD_ENTER | KEY_RELEASED_FLAG, keyboard1.getModifiers()});
    }
    void ali_release_back(uint32_t now) {
        const MenuBackHoldTracker::Release release = ali_back.release(now);
        if (release == MenuBackHoldTracker::RELEASE_SHORT)
            keyboard_queue->push({KEYD_LEFT, keyboard1.getModifiers()});
        else if (release == MenuBackHoldTracker::RELEASE_LONG)
            keyboard_queue->push({KEYD_MENU_BACK_LONG, keyboard1.getModifiers()});
    }

    void OnRelease(int key) {
        // Serial.printf("at millis()=%lu, OnRelease key=%04x \n", millis(), key);
        const uint32_t now = millis();
        if (!ali_button_release_is_bounce(key, now)) {
            switch (key) {
                case KNOB_BIG_CLICK: case KNOB_SMALL_2_CLICK:
                    ali_release_push(key);
                    break;
                case KEYPAD_C_4:
                    ali_release_back(now);
                    break;
            }
        }
        held = false;
    }

    void OnPress(int key) {
        // Serial.printf("at millis()=%lu, OnPress key=%04x \n", millis(), key);

        // Accept immediately, but suppress rapid re-presses of the same button.
        if (ali_button_press_is_bounce(key, millis())) {
            Debug_printf("Ignoring bounced Ali button key=%04x\n", key);
            return;
        }

        switch (key) {
            case KNOB_BIG_LEFT: case KNOB_SMALL_2_LEFT:
                keyboard_queue->push({KEYD_UP, keyboard1.getModifiers()});
                break;
            case KNOB_BIG_RIGHT: case KNOB_SMALL_2_RIGHT:
                keyboard_queue->push({KEYD_DOWN, keyboard1.getModifiers()});
                break;
            case KNOB_BIG_CLICK: case KNOB_SMALL_2_CLICK:
                ali_release_push(key);  // a release lost to the bounce filter: close it first
                ali_push_down[key == KNOB_BIG_CLICK ? 1 : 0] = true;
                keyboard_queue->push({KEYD_ENTER, keyboard1.getModifiers()});
                break;
            // midi panic hard
            case KEYPAD_A_2: keyboard_queue->push({'P', keyboard1.getModifiers()}); break;
            // toggle playing
            case KEYPAD_A_3: keyboard_queue->push({'~', keyboard1.getModifiers()}); break;
            case KEYPAD_A_4:
                // trigger 'restart'
                keyboard_queue->push({'r', keyboard1.getModifiers()});
                break;
            case KEYPAD_B_1:
                // toggle debug mode
                keyboard_queue->push({'h', keyboard1.getModifiers()});
                break;
            case KEYPAD_C_3:
                keyboard_queue->push({KEYD_HASH, keyboard1.getModifiers()});
                break;
            case KEYPAD_C_4:
                if (ali_back.is_down())
                    ali_release_back(millis());     // a release lost to the bounce filter
                ali_back.press(millis());          // acts on release (short) or while held (long)
                break;
            #ifdef ENABLE_TAPTEMPO
                case KEYPAD_C_1:
                    tapper->clock_tempo_tap();
                    break;
            #endif
            /*case KEYPAD_C_2:
                tapper->set_continue_locking(!tapper->continue_locking());
                break;*/
        }

        return;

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
                    //Serial.println("received key?");
                    keyboard_queue->push({key, keyboard1.getModifiers()});

                    currently_held.key = key;
                    currently_held.modifiers = keyboard1.getModifiers();
                    held = true;
                    last_retriggered = millis();
                    break;
            }

            already_pressing = false;
        }
    }

    /*void OnRawPress(uint8_t keycode) {
        Serial.printf("OnRawPress with keycode %i (%c), modifiers %i\n", keycode, keycode, keyboard1.getModifiers());
    }*/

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
            case KEYD_UP        : Debug_println(F("UP"));             menu->knob_left(); break;
            case KEYD_DOWN      : Debug_println(F("DN"));             menu->knob_right(); break;
            case KEYD_ESC       :
            case KEYD_LEFT      : 
            case KEYD_BACKSPACE : Debug_println(F("LEFT"));           menu->button_back(); break;
            case KEYD_RIGHT     : Debug_println(F("RIGHT"));
            case KEYD_ENTER     : Debug_println(F("selecting"));      menu->button_select(); break;
            case KEYD_ENTER | KEY_RELEASED_FLAG : menu->button_select_released(); break;
            case KEYD_MENU_BACK_LONG : Debug_println(F("back held"));  menu->button_back_hold(); break;
            case KEYD_HASH      : Debug_println(F("right-button"));   menu->button_right(); break;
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
            case 'h':
                menu->set_hide_pinned(!menu->get_hide_pinned());
                break;
            case '-':
                menu->quickjump_button_pressed();
                Serial_println(F("------------------------")); break;
            #endif
            case 'T':
                debug_stress_scene_load = true;
                break;
            case 't':
                debug_stress_scene_load = false;
                break;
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
            // case 'Q': case 'q':
            //     Serial_println(F("Toggling Re(q)all"));
            //     toggle_recall(key=='Q');
            //     break;
            #endif
            case 'r'            : 
                Serial_println(F("Setting (r)estart_on_next_bar"));
                set_restart_on_next_bar(true); 
                break;
            case '~': 
                Serial_println(F("Toggling (~p)laying"));
                if (conductor->is_playing()) {
                    conductor->stop();
                } else {
                    clock_continue();
                }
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
                        project->loadProjectNumber(key - adjust);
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
            if (ali_back.poll(millis()))
                keyboard_queue->push({KEYD_MENU_BACK_LONG, keyboard1.getModifiers()});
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

    void OnExtrasPress(uint32_t top, uint16_t code) {
        Serial_printf("OnExtrasPress top=0x%04x, code=0x%02x\n", top, code);
    }
    void OnExtrasRelease(uint32_t top, uint16_t code) {
        Serial_printf("OnExtrasPress top=0x%04x, code=0x%02x\n", top, code);
    }    

    #ifndef GDB_DEBUG
    FLASHMEM 
    #endif
    void setup_typing_keyboard() {
        // Serial.printf("setup_typing_keyboard: keyboard1=%p, hid1=%p\n", &keyboard1, &hid1);
        keyboard1.attachPress(OnPress);
        //keyboard1.attachRawPress(OnRawPress);
        keyboard1.attachRelease(OnRelease);

        keyboard1.attachExtrasPress(OnExtrasPress);
        keyboard1.attachExtrasRelease(OnExtrasRelease);
        // Serial.printf("setup_typing_keyboard: callbacks attached\n");
    }

    // void debug_keyboard_status() {
    //     Serial.printf("keyboard1 connected=%d, hid1 in use=%d\n", 
    //         (bool)keyboard1, (bool)hid1);
    // }
#endif