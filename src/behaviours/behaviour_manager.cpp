#include "Config.h"

#include "behaviours/behaviour_manager.h"

#include "behaviours/behaviour_apckey25.h"
#include "behaviours/behaviour_apcmini.h"
#include "behaviours/behaviour_gate_clocks.h"
#include "behaviours/behaviour_gate_sequencer.h"
#include "behaviours/behaviour_apc40mkii.h"
#include "behaviours/behaviour_bamble.h"
#include "behaviours/behaviour_beatstep.h"
#include "behaviours/behaviour_keystep.h"
#include "behaviours/behaviour_mpk49.h"
#include "behaviours/behaviour_subclocker.h"
#include "behaviours/behaviour_skulptsynth.h"
#include "behaviours/behaviour_craftsynth.h"
#include "behaviours/behaviour_chocolate.h"

#include "behaviours/behaviour_microlidian.h"
#include "behaviours/behaviour_xiaoserial.h"

#include "behaviours/behaviour_midilights.h"

#include "behaviours/behaviour_bitbox.h"
#include "behaviours/behaviour_neutron.h"
#include "behaviours/behaviour_lestrum.h"
#include "behaviours/behaviour_drumkit.h"
#include "behaviours/behaviour_kawair50.h"

#include "behaviours/behaviour_cvinput.h"
#include "behaviours/behaviour_cvoutput.h"

#include "behaviours/behaviour_dptlooper.h"
#include "behaviours/behaviour_midimuso.h"
#include "behaviours/behaviour_midimuso_4pv.h"
#include "behaviours/behaviour_midimuso_4mv.h"

#include "behaviours/behaviour_bedge.h"

#include "behaviours/behaviour_opentheremin.h"

#include "behaviours/behaviour_midibassproxy.h"
#include "behaviours/behaviour_arpeggiator.h"
#include "behaviours/behaviour_pcmidi.h"

#include "behaviours/behaviour_euclidianrhythms.h"
#include "behaviours/behaviour_turingmachine.h"
#include "behaviours/behaviour_acid.h"
#include "behaviours/behaviour_flexiarp.h"

#include "behaviours/behaviour_progression.h"

#include "behaviours/behaviour_displayer.h"

#include "behaviours/behaviour_midilooper.h"

#include "behaviours/behaviour_td3.h"

DeviceBehaviourManager *behaviour_manager = nullptr;

DeviceBehaviourManager* DeviceBehaviourManager::inst_ = nullptr;

#ifdef ENABLE_LOOPER
    VirtualBehaviour_MidiLooper *behaviour_midilooper = nullptr;
#endif
DeviceBehaviourManager* DeviceBehaviourManager::getInstance() {
    if (inst_ == nullptr) {
        inst_ = new DeviceBehaviourManager();
    }
    return inst_;
}

// convenience function
void behaviour_manager_kill_all_current_notes () {
    behaviour_manager->kill_all_current_notes();
    //Serial_printf("!!!! behaviour_manager_kill_all_current_notes\n");
}

#ifdef ENABLE_SCALES
    void behaviour_manager_notify_harmony_changed() {
        behaviour_manager->notify_harmony_changed();
    }
#endif

//FLASHMEM
void setup_behaviour_manager() {
    #ifdef __arm__
        { extern unsigned long _estack; uint32_t _sp; asm volatile("mov %0, sp" : "=r"(_sp)); Serial_printf("setup_behaviour_manager() frame depth from _estack: %u bytes\n", (uint32_t)&_estack - _sp); Serial_flush(); }
    #endif
    behaviour_manager =DeviceBehaviourManager::getInstance();

    #ifdef ENABLE_PROGRESSION
        behaviour_progression = new VirtualBehaviour_Progression();
        behaviour_manager->registerBehaviour(behaviour_progression, false);
    #endif

    #ifdef ENABLE_CLOCKS
        behaviour_clock_gates = new VirtualBehaviour_ClockGates(gate_manager, BANK_CLOCK);
        behaviour_manager->registerBehaviour(behaviour_clock_gates, false);
    #endif
    #ifdef ENABLE_SEQUENCER
        behaviour_sequencer_gates = new VirtualBehaviour_SequencerGates(gate_manager, BANK_SEQ);
        behaviour_manager->registerBehaviour(behaviour_sequencer_gates, false);
    #endif

    #ifdef ENABLE_EUCLIDIAN
        behaviour_euclidianrhythms = new VirtualBehaviour_EuclidianRhythms();
        behaviour_manager->registerBehaviour(behaviour_euclidianrhythms);
    #endif

    #ifdef ENABLE_FLEXIARP
        behaviour_flexiarp = new VirtualBehaviour_FlexiArp();
        behaviour_manager->registerBehaviour(behaviour_flexiarp);
    #endif

    #ifdef ENABLE_TURINGMACHINE
        behaviour_turingmachine = new VirtualBehaviour_TuringMachine();
        behaviour_manager->registerBehaviour(behaviour_turingmachine);
    #endif

    #ifdef ENABLE_ACID
        behaviour_acid = new VirtualBehaviour_Acid();
        behaviour_manager->registerBehaviour(behaviour_acid);
    #endif

    #ifdef ENABLE_LOOPER
        extern MIDITrack midi_loop_track;  // defined in src/midi/midi_looper.cpp
        behaviour_midilooper = new VirtualBehaviour_MidiLooper();
        behaviour_midilooper->track = &midi_loop_track;
        behaviour_manager->registerBehaviour(behaviour_midilooper);
    #endif

    #ifdef ENABLE_APCKEY25
        behaviour_apckey25 = new DeviceBehaviour_APCKey25();
        behaviour_manager->registerBehaviour(behaviour_apckey25);
    #endif

    #ifdef ENABLE_APCMINI
        behaviour_apcmini = new DeviceBehaviour_APCMini();
        #ifdef ENABLE_LOOPER
            behaviour_apcmini->loop_track = behaviour_midilooper->track;
        #endif
        behaviour_manager->registerBehaviour(behaviour_apcmini);
    #endif

    #ifdef ENABLE_APC40MKII
        behaviour_apc40mkii = new DeviceBehaviour_APC40MKII();
        behaviour_manager->registerBehaviour(behaviour_apc40mkii);
    #endif

    #ifdef ENABLE_BAMBLE
        behaviour_manager->registerBehaviour(behaviour_bamble);
    #endif

    #ifdef ENABLE_BEATSTEP
        behaviour_manager->registerBehaviour(behaviour_beatstep);
        #ifdef ENABLE_BEATSTEP_2
            behaviour_manager->registerBehaviour(behaviour_beatstep_2);
        #endif
        //behaviour_beatstep->debug = true;
    #endif

    #ifdef ENABLE_KAWAI_R50
        behaviour_kawair50 = new DeviceBehaviour_KawaiR50();
        behaviour_manager->registerBehaviour(behaviour_kawair50);
        behaviour_kawair50->connect_device_output(&ENABLE_KAWAI_R50);
    #endif

    #ifdef ENABLE_KEYSTEP
        behaviour_keystep = new DeviceBehaviour_Keystep();
        behaviour_manager->registerBehaviour(behaviour_keystep);
    #endif
    
    #ifdef ENABLE_TD3
        behaviour_td3 = new Behaviour_SimpleWrapperUSB<DividedClockedBehaviour>("TD3", 0x1397, 0x1226);
    #endif
    
    #ifdef ENABLE_MPK49
        behaviour_mpk49 = new DeviceBehaviour_mpk49();
        #ifdef ENABLE_LOOPER
            behaviour_mpk49->loop_track = &mpk49_loop_track;
        #endif
        behaviour_manager->registerBehaviour(behaviour_mpk49);
    #endif

    #ifdef ENABLE_MICROLIDIAN
        behaviour_microlidian = new DeviceBehaviour_Microlidian();
        behaviour_manager->registerBehaviour(behaviour_microlidian);
        #if defined(ENABLE_MICROLIDIAN) && defined(ENABLE_XIAOSERIAL) && defined(ENABLE_USBSERIAL)
            behaviour_manager->registerBehaviour(behaviour_xiaoserial);
        #endif
    #endif

    #ifdef ENABLE_MIDILIGHTS
        #ifdef ENABLE_MIDILIGHTS_DEDICATED
            behaviour_midilights = new DeviceBehaviour_MIDILights();
            behaviour_manager->registerBehaviour(behaviour_midilights);
        #else
            behaviour_manager->registerBehaviour(new Behaviour_SimpleWrapperUSB<DividedClockedBehaviour>("MIDILights", 0x1337, 0x117e));
        #endif
    #endif

    #ifdef ENABLE_SUBCLOCKER_DEDICATED
        behaviour_subclocker = new DeviceBehaviour_Subclocker();
        behaviour_manager->registerBehaviour(behaviour_subclocker);
    #elif ENABLE_SUBCLOCKER
        behaviour_manager->registerBehaviour(new Behaviour_USBSimpleDividedClockedWrapper<>("Subclocker", 0x1337, 0x1337));
    #endif

    #ifdef ENABLE_CHOCOLATEFEET_USB
        Serial_println(F("about to register DeviceBehaviour_Chocolate...")); Serial_flush();
        behaviour_chocolate = new DeviceBehaviour_Chocolate();
        behaviour_manager->registerBehaviour(behaviour_chocolate);
        Serial_println(F("Finished registering")); Serial_flush();
    #endif

    #ifdef ENABLE_LESTRUM
        Serial_println(F("about to register behaviour_lestrum...")); Serial_flush();
        behaviour_manager->registerBehaviour(behaviour_lestrum);
        Serial_println(F("Finished registering - connecting!")); Serial_flush();
        behaviour_lestrum->connect_device_input(&ENABLE_LESTRUM);
        Serial_println(F("Finished connect_device_input")); Serial_flush();
    #endif
    
    #ifdef ENABLE_DRUMKIT
        Serial_println(F("about to register behaviour_drumkit...")); Serial_flush();
        behaviour_manager->registerBehaviour(behaviour_drumkit);
        behaviour_drumkit->connect_device_input(&ENABLE_DRUMKIT);
        Serial_println(F("Finished registering")); Serial_flush();
    #endif

    #if defined(ENABLE_CV_INPUT) && defined(ENABLE_CV_INPUT_PITCH)
        Serial_println(F("about to register behaviour_cvinput...")); Serial_flush();
        behaviour_manager->registerBehaviour(behaviour_cvinput_1);
        behaviour_manager->registerBehaviour(behaviour_cvinput_2);
        behaviour_manager->registerBehaviour(behaviour_cvinput_3);
        Serial_println(F("Finished registering")); Serial_flush();
    #endif

    #ifdef ENABLE_CV_OUTPUT
        // loop over the cvoutput_configs and add behaviours for each
        for (size_t i=0; i < cvoutput_configs_size ; i++) {
            cvoutput_config_t config = cvoutput_configs[i];
            Serial_printf("[%i/%i]: about to register behaviour_cvoutput_%i...\n", i+1, cvoutput_configs_size, i+1); Serial_flush();
            DeviceBehaviour_CVOutput<DAC8574> *behaviour_cvoutput = new DeviceBehaviour_CVOutput<DAC8574>(
                (String("CV Pitch Output ") + String(i+1)).c_str(),
                config.address,
                config.dac_extended_address,
                (String("CVPO") + String(i+1) + "-").c_str(),
                &Wire,
                config.channels
            );
            if (config.gate_bank!=-1)
                behaviour_cvoutput->set_gate_outputter(gate_manager, config.gate_bank, config.gate_offset);
            cvoutput_configs[i].behaviour = behaviour_cvoutput;
            behaviour_manager->registerBehaviour(behaviour_cvoutput);
            parameter_manager->addI2COutputDevice(
                (String("CVPO") + String(i+1)).c_str(),
                &Wire,
                config.address
            );
            Serial_println(F("Finished registering")); Serial_flush();
        }
    #endif

    #ifdef ENABLE_OPENTHEREMIN
        behaviour_opentheremin = new DeviceBehaviour_OpenTheremin();
        behaviour_manager->registerBehaviour(behaviour_opentheremin);
    #endif

    #ifdef ENABLE_DPT_LOOPER
        behaviour_manager->registerBehaviour(behaviour_dptlooper);
        behaviour_dptlooper->connect_device_output(&ENABLE_DPT_LOOPER);
    #endif

    behaviour_midibassproxy = new MIDIBassBehaviourProxy();
    behaviour_manager->registerBehaviour(behaviour_midibassproxy);

    behaviour_arpeggiator = new VirtualBehaviour_Arpeggiator();
    behaviour_manager->registerBehaviour(behaviour_arpeggiator);

    #ifdef ENABLE_PC_MIDI_BEHAVIOUR
        behaviour_pcmidi = new VirtualBehaviour_PCMIDI();
        behaviour_manager->registerBehaviour(behaviour_pcmidi);
    #endif

    #ifdef ENABLE_CRAFTSYNTH_USB
        Serial_println(F("about to register DeviceBehaviour_CraftSynth...")); Serial_flush();
        behaviour_manager->registerBehaviour(behaviour_craftsynth);
        Serial_println(F("Finished registering")); Serial_flush();
    #endif

    #ifdef ENABLE_SKULPTSYNTH
        Serial_println(F("about to register DeviceBehaviour_SkulptSynth...")); Serial_flush();
        behaviour_manager->registerBehaviour(behaviour_skulptsynth);
        #ifdef ENABLE_SKULPTSYNTH_SERIAL
            behaviour_skulptsynth->connect_device_output(&ENABLE_SKULPTSYNTH_SERIAL);
        #endif
        Serial_println(F("Finished registering")); Serial_flush();
    #endif
    
    #ifdef ENABLE_BITBOX
        Serial_println(F("about to register behaviour_bitbox...")); Serial_flush();
        //behaviour_manager->registerBehaviour(behaviour_bitbox);
        #ifdef ENABLE_BITBOX_DEDICATED
            //
        #else
            behaviour_bitbox = new Behaviour_SimpleWrapper<DeviceBehaviourSerialBase,DividedClockedBehaviour>("BitBox", false, true);
        #endif
        behaviour_manager->registerBehaviour(behaviour_bitbox);
        Serial_println(F("Bitbox: connecting device output..")); Serial_flush();
        behaviour_bitbox->connect_device_output(&ENABLE_BITBOX);
        Serial_println(F("Bitbox: Finished registering.")); Serial_flush();
    #endif

    #ifdef ENABLE_NEUTRON
        Serial_println(F("about to register behaviour_neutron...")); Serial_flush();
        behaviour_manager->registerBehaviour(behaviour_neutron);
        behaviour_neutron->connect_device_output(&ENABLE_NEUTRON);
        Serial_println(F("Finished registering")); Serial_flush();
    #endif

    #ifdef ENABLE_MIDIMUSO
        behaviour_manager->registerBehaviour(behaviour_midimuso);
        behaviour_midimuso->connect_device_output(&ENABLE_MIDIMUSO);
    #endif
    #ifdef ENABLE_MIDIMUSO_4PV
        behaviour_midimuso_4pv = new Behaviour_SimpleWrapper<DividedClockedBehaviour,DeviceBehaviourSerialBase>("MIDIMUSO CV-12 4PV", false, true);
        behaviour_midimuso_4pv->TUNING_OFFSET = -3; // because MIDI MUSO CV12's tuning is based on 1V=A, not 1V=C
        behaviour_midimuso_4pv->connect_device_output(&ENABLE_MIDIMUSO_4PV);
        behaviour_manager->registerBehaviour(behaviour_midimuso_4pv);        
    #endif
    #ifdef ENABLE_MIDIMUSO_4MV
        Serial_println(F("about to register behaviour_midimuso_4mv...")); Serial_flush();
        behaviour_midimuso_4mv->connect_device_output(&ENABLE_MIDIMUSO_4MV);
        behaviour_manager->registerBehaviour(behaviour_midimuso_4mv);
        Serial_println(F("Finished registering")); Serial_flush();
    #endif

    #ifdef ENABLE_BEHRINGER_EDGE_USB
        behaviour_manager->registerBehaviour(new Behaviour_SimpleWrapperUSB<DividedClockedBehaviour>("BEdge", 0x1397, 0x125A));
    #elif defined(ENABLE_BEHRINGER_EDGE_SERIAL)
        Behaviour_SimpleWrapper<DividedClockedBehaviour,DeviceBehaviourSerialBase> *bedge 
            = new Behaviour_SimpleWrapper<DividedClockedBehaviour,DeviceBehaviourSerialBase>("Bedge", false, false);
        bedge->connect_device_output(&ENABLE_BEHRINGER_EDGE_SERIAL);
        behaviour_manager->registerBehaviour(bedge);
    #elif defined(ENABLE_BEHRINGER_EDGE_SERIAL_DEDICATED)
        DeviceBehaviour_Bedge_Serial *bedge = new DeviceBehaviour_Bedge_Serial();
        bedge->connect_device_output(&ENABLE_BEHRINGER_EDGE_SERIAL_DEDICATED);
        behaviour_manager->registerBehaviour(bedge);
    #elif defined(ENABLE_BEHRINGER_EDGE_USB_DEDICATED)
        behaviour_bedge = new DeviceBehaviour_Bedge();
        behaviour_manager->registerBehaviour(behaviour_bedge);            
    #endif

    #ifdef ENABLE_WORKSHOP_COMPUTER
        Behaviour_SimpleWrapperUSB<DividedClockedBehaviour> *behaviour_workshop_computer 
            = new Behaviour_SimpleWrapperUSB<DividedClockedBehaviour>("Workshop Computer", 0x2E8A, 0x10C1);
        behaviour_manager->registerBehaviour(behaviour_workshop_computer);
    #endif

    behaviour_manager->registerBehaviour(behaviour_displayer);

    // NOTE: setup_saveable_settings() is now driven by sl_setup_all() in setup_saveloadlib()
    // (behaviour_manager is a child of SettingsRoot; no standalone call needed here)
    Serial_println(F("Exiting setup_behaviour_manager()"));
}


#ifdef ENABLE_SCREEN
    #include "menuitems.h"
    #include "menuitems_lambda.h"
    #include "menuitems_quickpage.h"
    #include "mymenu/menu_midi_routing.h"

    #if defined(MENU_STARTUP_PROFILE)
        static const uint8_t BEHAVIOUR_MENU_PROFILE_TOP_COUNT = 8;
        struct BehaviourMenuProfileEntry {
            const char *label;
            uint32_t elapsed_us;
        };
        static BehaviourMenuProfileEntry behaviour_menu_profile_top[BEHAVIOUR_MENU_PROFILE_TOP_COUNT];
        static uint8_t behaviour_menu_profile_top_count = 0;

        static void record_behaviour_menu_profile(const char *label, uint32_t elapsed_us) {
            uint8_t position = 0;
            while (position < behaviour_menu_profile_top_count &&
                   behaviour_menu_profile_top[position].elapsed_us >= elapsed_us)
                ++position;
            if (position >= BEHAVIOUR_MENU_PROFILE_TOP_COUNT)
                return;

            if (behaviour_menu_profile_top_count < BEHAVIOUR_MENU_PROFILE_TOP_COUNT)
                ++behaviour_menu_profile_top_count;
            for (uint8_t index = behaviour_menu_profile_top_count - 1; index > position; --index)
                behaviour_menu_profile_top[index] = behaviour_menu_profile_top[index - 1];
            behaviour_menu_profile_top[position].label = label;
            behaviour_menu_profile_top[position].elapsed_us = elapsed_us;
        }
    #endif

    //FLASHMEM  causes a section type conflict with virtual void DeviceBehaviourUltimateBase::setup_callbacks()
    void DeviceBehaviourManager::create_all_behaviour_menu_items(Menu *menu) {
        Serial_println("Starting create_all_behaviour_menu_items"); Serial_flush();

        #if defined(MENU_STARTUP_PROFILE)
            behaviour_menu_profile_top_count = 0;
            uint32_t behaviour_menu_started_at_us = micros();
            uint32_t behaviour_creation_total_us = 0;
            uint16_t behaviour_creation_count = 0;
        #endif

        menu->add_page("QuickJumpBehaviours", C_WHITE, true, "Navigation");
        CustomQuickPagesMenuItem *quickjump = new CustomQuickPagesMenuItem("QuickJump to Behaviours");
        menu->add(quickjump);
        page_t *started_page = menu->get_selected_page();   // for remembering what page the quickjump menu itself is
        
        // add the behaviours quickjump page to the 'main' menu quickjump list
        menu->remember_opened_page(
            menu->get_page_index_for_name(menu->get_selected_page()->title), 
            true
        );

        unsigned int i = 0;
        for (auto* behaviour : *behaviours) {
            tft_print(".");
            Serial_printf("about to create_single_behaviour_menu_items() for behaviour %i/%i", i+1, behaviours->size());
            Serial_flush();
            if (behaviour==nullptr) {
                Serial_println("\tgot a nullptr behaviour!");
                ++i;
                continue;
            } else {
                Serial_printf(" ('%s')\n", behaviour->get_label());
            }
            Serial_flush();

            // TODO: we want to do something here where we can tell whether a behaviour should get an entire page or whether it can be combined
            // and then if it can be combined (eg if it only has very basic controls on it) then skip it in this loop and create a combined page
            // for them all later...
            #if defined(MENU_STARTUP_PROFILE)
                uint32_t behaviour_started_at_us = micros();
            #endif
            this->create_single_behaviour_menu_items(menu, behaviour);
            #if defined(MENU_STARTUP_PROFILE)
                uint32_t behaviour_elapsed_us = micros() - behaviour_started_at_us;
                behaviour_creation_total_us += behaviour_elapsed_us;
                ++behaviour_creation_count;
                record_behaviour_menu_profile(behaviour->get_label(), behaviour_elapsed_us);
            #endif

            // add the behaviour's "Go to" page (normally its first page) to the behaviour quickjump;
            // behaviours that made no page are skipped
            if (behaviour->routing_page_index >= 0) {
                page_t *behaviour_page = menu->get_page(behaviour->routing_page_index);
                if (behaviour_page != nullptr && behaviour_page != started_page)
                    quickjump->add_page(behaviour_page);
            }
            Serial_printf("...created, free ram is now %u\n", freeRam());
            //started_page = menu->get_selected_page();
            ++i;
        }
        tft_print("\n");

        #if defined(MENU_STARTUP_PROFILE)
            uint32_t behaviour_menu_elapsed_us = micros() - behaviour_menu_started_at_us;
            Serial_printf(
                "Behaviour menu profile: loop=%lu us, create_single total=%lu us, behaviours=%u\n",
                (unsigned long)behaviour_menu_elapsed_us,
                (unsigned long)behaviour_creation_total_us,
                behaviour_creation_count);
            for (uint8_t index = 0; index < behaviour_menu_profile_top_count; ++index) {
                Serial_printf("  slow[%u] %s: %lu us\n",
                    index + 1,
                    behaviour_menu_profile_top[index].label,
                    (unsigned long)behaviour_menu_profile_top[index].elapsed_us);
            }
        #endif

        // create a page for holding recall/save options from every behaviour
        // TODO: rebuild recall-parameter UI using saveloadlib settings tree
        /*
        menu->add_page("Recall parameters");
        for (unsigned int i = 0 ; i < behaviours->size() ; i++) {
            tft_print("!");
            Serial_printf("about to set up Recall parameters () for behaviour %i/%i ", i+1, behaviours->size());
            Serial_flush();
            DeviceBehaviourUltimateBase *behaviour = behaviours->get(i);
            if (behaviour==nullptr) {
                Serial_println("\t -- got a nullptr behaviour!");
                continue;
            } else {
                Serial_printf("\t(named %s)\n", behaviour->get_label());
            }
            LinkedList<SaveableParameterBase*> *saveables = behaviour->saveable_parameters;
            if(saveables==nullptr || saveables->size()==0) 
                continue;
            menu->add(
                new SeparatorMenuItem(behaviour->get_label()),
                behaviour->colour
            );
            const char *last_category = nullptr;
            ObjectMultiToggleControl *recall_selector = nullptr; //new ObjectMultiToggleControl(behaviour->get_label(), saveables);
            for (unsigned int i = 0 ; i < saveables->size() ; i++) {
                debug_free_ram();
                SaveableParameterBase *p = saveables->get(i);
                Serial_printf("\t\tadding menus for recall parameter %i/%i: %s\n", i+1, saveables->size(), p->niceify()); Serial_flush();
                if (last_category!=p->category_name) {
                    //menu->add(new SeparatorMenuItem(p->category_name), behaviour->colour);
                    recall_selector = new ObjectMultiToggleControl(p->category_name, true);
                    menu->add(recall_selector, behaviour->colour);
                }
                recall_selector->addItem(new SaveableParameterOptionToggle(p));
                // menu->add(
                //     new LambdaToggleControl(p->niceify(), 
                //         [p](bool v) -> void { p->set_recall_enabled(v); },
                //         [p]() -> bool { return p->is_recall_enabled(); }
                //     ),
                //     behaviour->colour
                // );

                last_category = p->category_name;
            }
        }
        */ // end TODO comment
        tft_print("\n");

        Serial_println("Finished in create_all_behaviour_menu_items"); Serial_flush();
    }

    //FLASHMEM
    // create the menuitems relating to a behaviour's parameters and saveableparameters
    //FLASHMEM
    void DeviceBehaviourManager::create_single_behaviour_menu_items(Menu *menu, DeviceBehaviourUltimateBase *behaviour) {
            // primary endpoints registered without an owner (eg via a non-behaviour wrapper) belong to this behaviour
            if (midi_matrix_manager != nullptr) {
                if (behaviour->source_id >= 0 && midi_matrix_manager->get_source_owner(behaviour->source_id) == nullptr)
                    midi_matrix_manager->set_source_owner(behaviour->source_id, behaviour);
                if (behaviour->target_id >= 0 && midi_matrix_manager->get_target_owner(behaviour->target_id) == nullptr)
                    midi_matrix_manager->set_target_owner(behaviour->target_id, behaviour);
            }
            // nullptr when the behaviour owns no matrix endpoints
            MenuItem *routing_panel = make_midi_routing_panel(behaviour);

            // The behaviour's own page (separator, routing panel, returned items, parameters).
            // Created BEFORE make_menu_items() whenever we already know it's needed, so it comes
            // ahead of any pages the behaviour builds itself (eg Euclidian's pattern pages).
            // (Inserting it in front afterwards would shift page indices already stored, eg QuickJump's.)
            uint16_t group_colour = C_WHITE;
            int own_page = -1;
            auto create_own_page = [&]() {
                group_colour = behaviour->colour = menu->get_next_colour();
                // todo: get the page group from the behaviour itself, so that can group multiple behaviours together
                own_page = menu->add_page(behaviour->get_label(), group_colour, behaviour->is_page_scrollable(), "Behaviours");
                menu->add(new SeparatorMenuItem(behaviour->get_label()), group_colour);
                if (routing_panel != nullptr)
                    menu->add(routing_panel, group_colour);
            };
            const bool dedicated_parameters = behaviour->has_parameters() && behaviour->show_dedicated_parameters_page();
            if (routing_panel != nullptr || dedicated_parameters)
                create_own_page();

            Serial_printf(F("\tDeviceBehaviourManager::make_menu_items: calling make_menu_items on behaviour '%s'...\n"), behaviour->get_label()); Serial_flush();
            //debug_free_ram();
            const unsigned int first_custom_page = menu->pages->size();
            MenuItemList *menuitems = behaviour->make_menu_items();
            const bool made_custom_pages = menu->pages->size() > first_custom_page;
            Serial_printf(F("\tDeviceBehaviourManager::make_menu_items: done calling make_menu_items on behaviour '%s'\n"), behaviour->get_label()); Serial_flush();

            if (own_page < 0 && menuitems->size() > 0)
                create_own_page();      // only returned items: the page goes after any custom pages, as before
            else if (own_page >= 0 && made_custom_pages)
                menu->select_page(own_page);    // back to our page for the returned items and parameters

            // "Go to" this behaviour (routing panels, Session...) lands on its FIRST page, unless the
            // behaviour chose one itself by setting routing_page_index in make_menu_items().
            // Every endpoint owned by this behaviour resolves its jump target through this.
            if (behaviour->routing_page_index < 0) {
                if (own_page >= 0 && (!made_custom_pages || own_page < (int)first_custom_page))
                    behaviour->routing_page_index = own_page;
                else if (made_custom_pages)
                    behaviour->routing_page_index = first_custom_page;
            }

            if (menuitems->size()>0) {
                Serial_printf(F("\t\tGot %i items, adding them to menu...\n"), menuitems->size()); Serial_flush();
                menu->add(menuitems, group_colour);
                Serial_println("added.");
            }

            // todo: move this into behaviour's make_menu_items? not doing this currently because would need to add it manually to every subclass's make_menu_items...
            if (behaviour->has_parameters() && behaviour->show_dedicated_parameters_page()) {
                Serial_print("doing addParameterSubMenuItems.."); Serial_flush(); 
                debug_free_ram();
                parameter_manager->addParameterSubMenuItems(
                    menu, 
                    behaviour->get_label(), 
                    behaviour->get_parameters(),
                    group_colour
                );
                Serial_println("done."); Serial_flush(); 
            }

    }
#endif