#include "Config.h"

#include "menu.h"
#include "debug.h"
#include "mymenu/menu_usb.h"
#include "mymenu/menu_behaviours.h"
#include "menuitems_numbers.h"
#include "submenuitem_bar.h"
#include "menuitems_lambda.h"

#include "storage.h"

#include <TimeLib.h>

#ifdef ENABLE_GATES_MCP23S17
    #include "MCP23S17.h"
#endif
#ifdef ENABLE_CV_INPUT
    #include "ADS1X15.h"
#endif
#ifdef ENABLE_CV_OUTPUT
    #include "cv_output.h"
#endif
#ifdef USE_UCLOCK
    #include "uClock.h"
    #include "mymenu/menu_uclockdebug.h"
#endif
#ifdef ENABLE_STORAGE
    #include "saveloadlib.h"
#endif

#include "__version.h"

#include "ram_stuff.h"
#ifdef MENU_ITEM_ARENA
    #include <menu_arena.h>
#endif

extern bool debug_flag, debug_stress_scene_load;

class SystemDebugPanel : public MenuItem {
    public:
        SystemDebugPanel() : MenuItem("Debug") {
            // this->flags.selectable = false;
        }

        virtual int display(Coord pos, bool selected, bool opened) override {
            unsigned long time = millis()/1000;
            tft->setCursor(pos.x,pos.y);

            // live stats
            pos.y = header("System Status:", pos, selected, opened);

            // build info
            tft->println("Build info:");
            tft->println("  PIO Env: " ENV_NAME);
            tft->println("  Git info: " COMMIT_INFO);
            tft->println("  Built at " __TIME__ " on " __DATE__);

            // RAM info
            tft->println();
            tft->println("RAM info:");
            tft->printf("  Free RAM: %u bytes\n", freeRam());

            #ifdef ARDUINO_TEENSY41
                tft->printf("  Free extRAM: %u bytes at boot\n", freeExtRam(false));
                tft->printf("  PSRAM clock: %i MHz\n", psram_clocked_at);
            #endif

            #ifdef MENU_ITEM_ARENA
                MenuItemArena *arena = menu_item_get_arena();
                if (arena != nullptr) {
                    tft->printf("  Menu arena: %lu/%lu KB\n",
                        (unsigned long)(arena->bytes_used() / 1024),
                        (unsigned long)(arena->bytes_capacity() / 1024));
                    tft->printf("  Alloc/fallback: %lu/%lu (%lu B)\n",
                        (unsigned long)arena->allocation_count(),
                        (unsigned long)arena->heap_fallback_count(),
                        (unsigned long)arena->heap_fallback_bytes());
                }
            #endif

            #ifdef ENABLE_STORAGE
                SL_TreeCounts sl_counts = sl_count_tree(SL_ROOT);
                tft->printf("  Save tree: %u nodes %u settings ~%lu KB\n", sl_counts.nodes, sl_counts.settings, (unsigned long)sl_counts.bytes/1024);
            #endif

            return tft->getCursorY();
        }
};

class DevicesDebugPanel : public MenuItem {
    public:
    DevicesDebugPanel() : MenuItem("Devices") {
        // this->flags.selectable = false;
    }

    virtual int display(Coord pos, bool selected, bool opened) override {
        // Implement the display logic for the DevicesDebugPanel here
        
        // unsigned long time = millis()/1000;
        tft->println("Devices:");

        tft->print("  USB host serial: ");
        tft->print(Serial?"connected\n":"not connected\n");

        #ifdef ENABLE_GATES_MCP23S17
            tft->printf("  MCP23S17 version: %s\n", (char*)MCP23S17_LIB_VERSION);
            // todo: show the configured MCP23S17 devices and their addresses
        #endif

        #ifdef ENABLE_CV_INPUT
            tft->printf("  ADS1X15  version: %s", (char*)ADS1X15_LIB_VERSION);
            tft->printf(" @ 0x%2x", ENABLE_CV_INPUT);
            #ifdef ENABLE_CV_INPUT_2
                tft->printf(",0x%2x\n", ENABLE_CV_INPUT_2);
            #endif
            tft->println();
        #endif

        #ifdef ENABLE_CV_OUTPUT
            // loop over the cvoutput_configs array
            for (size_t i = 0 ; i < cvoutput_configs_size ; i++) {
                if (i==0) {
                    tft->printf("  DAC8574  version: %-6s", (char*)DAC8574_LIB_VERSION);
                } else {
                    tft->print ("\n                          ");
                }
                cvoutput_config_t config = cvoutput_configs[i];
                tft->printf("@ 0x%2x ext %i", config.address, config.dac_extended_address);
            }
            tft->println();
        #endif

        #ifdef ENABLE_PARAMETERS
            if (parameter_manager->i2c_probe_table != nullptr) {
                char summary[MAX_MESSAGE_LENGTH];
                const I2CProbeRole roles[] = { I2CProbeRole::CVInput, I2CProbeRole::CVOutput };
                for (I2CProbeRole role : roles) {
                    if (parameter_manager->i2c_probe_table->format_summary(role, summary, sizeof(summary)))
                        tft->printf("  %s\n", summary);
                }
            }
        #endif

        tft->println();

        return tft->getCursorY();
    }
};

class StatusDebugPanel : public MenuItem {
    public:
    StatusDebugPanel() : MenuItem("Status") {
        // this->flags.selectable = false;
    }

    virtual int display(Coord pos, bool selected, bool opened) override {
        // Implement the display logic for the StatusDebugPanel here

        unsigned long time = millis()/1000;

        tft->println("Stats:");

        tft->printf("  Uptime: %02luh %02lum %02lus\n", time/60/60, (time/60)%60, (time)%60);
        tft->printf("  Tick:   %lu\n", ticks);
        tft->printf("  RTC datetime: %04i-%02i-%02i %02i:%02i:%02i\n", year(), month(), day(), hour(), minute(), second());

        #ifdef ENABLE_PARAMETERS
            // how many menus and modulation sources are available?
            tft->printf("  Parameters: %i   Mod sources: %i\n", 
                parameter_manager->available_parameters->size(),
                parameter_manager->available_inputs->size()
            );
        #endif

        // How many behaviours?
        tft->printf("  Behaviours: %i (total)\n", behaviour_manager->behaviours->size());
        tft->printf("    Virtual: %i  \n", behaviour_manager->behaviours_virtual->size());
        // behaviours_usb is only allocated with USB host enabled
        const int usb_behaviour_count = behaviour_manager->behaviours_usb ? behaviour_manager->behaviours_usb->size() : 0;
        tft->printf("    MIDI-DIN: %i  MIDI-USB: %i\n", behaviour_manager->behaviours_serial->size(), usb_behaviour_count);
        #ifdef ENABLE_USBSERIAL
            tft->printf("    Serial-USB: %i\n", behaviour_manager->behaviours_usbserial->size());
        #endif

        // How many menu pages?
        tft->printf("  Menu pages: %i\n", menu->pages->size());

        tft->println();

        return tft->getCursorY(); 
    }
};


#ifndef GDB_DEBUG
//FLASHMEM // void setup_debug_menu() causes a section type conflict with void Menu::start()
#endif
void setup_debug_menu() {

    // -- Set up the uClock debug page
    #ifdef USE_UCLOCK
        menu->add_page("uClock", TFT_CYAN, false, "Debug");
        menu->add(new UClockDebugPanel());
    #endif

    // -- Set up the Behaviours/USB debug page
    menu->add_page("Behaviours/USB", TFT_CYAN, true, "Debug");

    #ifdef ENABLE_USB
        USBDevicesPanel *usbdevices_panel = new USBDevicesPanel();
        menu->add(usbdevices_panel);
    #endif

    BehavioursPanel *behaviours_panel = new BehavioursPanel();
    menu->add(behaviours_panel);

    #ifdef ENABLE_USB
        menu->add_page("USB Debug", TFT_CYAN, false, "Debug");
        SubMenuItemBar *usb_debug_bar = new SubMenuItemBar("USB diagnostics");
        usb_debug_bar->add(new ActionItem("Dump status", dump_usb_diagnostics));
        usb_debug_bar->add(new ActionConfirmItem("Clear error", USBHost::clearDiagnosticInfo));
        menu->add(usb_debug_bar);
        menu->add(new USBHostDebugPanel());
    #endif

    // -- Set up the general debug page
    menu->add_page("Debug", TFT_CYAN, true, "Debug");
    menu->remember_opened_page();

    ActionConfirmItem *reset_control = new ActionConfirmItem("RESET TEENSY?", reset_teensy);
    menu->add(reset_control);

    SubMenuItemBar *bar = new SubMenuItemBar("Debug");

    LambdaToggleControl *debug_times_control = new LambdaToggleControl("Render times", [=](bool v) -> void { menu->setDebugTimes(v); }, [=]() -> bool { return menu->isDebugTimes(); }, nullptr);
    bar->add(debug_times_control);
    LambdaToggleControl *profiler_control = new LambdaToggleControl("Profiler", [=](bool v) -> void { menu->setProfileEnable(v); }, [=]() -> bool { return menu->isProfileEnable(); }, nullptr);
    bar->add(profiler_control);

    bar->add(new NumberControl<bool>("Extra", (bool*)&debug_flag, debug_flag, false, true));
    #if defined(ENABLE_CONTROLLER_KEYBOARD) || defined(ENABLE_TYPING_KEYBOARD)
        bar->add(new NumberControl<bool>("InSaNe", (bool*)&debug_stress_scene_load, debug_flag, false, true));
    #endif
    menu->add(bar);

    menu->add(new SystemDebugPanel());
    menu->add(new StatusDebugPanel());
    menu->add(new DevicesDebugPanel());

    SubMenuItemBar *crashreport_bar = new SubMenuItemBar("CrashReport");
    crashreport_bar->add(new ActionItem("Dump log", storage::dump_crashreport_log));
    crashreport_bar->add(new ActionConfirmItem("Clear log", storage::clear_crashreport_log));
    crashreport_bar->add(new ActionConfirmItem("ForceCrash", storage::force_crash));
    menu->add(crashreport_bar);

    setup_messages_menu();

}