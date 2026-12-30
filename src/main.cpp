#if defined(__arm__) && defined(CORE_TEENSY)
  //#define byte uint8_t
  #define F(X) X
#endif

// Experimental: do parameter updates inside very fast ISR
// seems to improve CV input rates, although not output rates?
// #define PARAMETERS_UPDATED_IN_ISR
// #define TIME_BETWEEN_CV_INPUT_UPDATES 0 // in milliseconds

#include <Arduino.h>

#if defined(ENABLE_USB_WATCHDOG)
  #include <Watchdog_t4.h>
  static WDT_T4<WDT1> runtime_watchdog;
#endif

#include "BootConfig.h"
#include "Config.h"
#ifdef ENABLE_SESSION
  #include "session/session_lanes.h"
#endif
#include "transport_state.h"

#if defined(GDB_DEBUG) or defined(USB_MIDI16_DUAL_SERIAL)
  #include "TeensyDebug.h"
  #pragma GCC optimize ("O0")
#endif

#include "ram_stuff.h"

#ifdef MENU_ITEM_ARENA
  #include <menu_arena.h>
  #ifndef MENU_ITEM_ARENA_POOL_SIZE
    #define MENU_ITEM_ARENA_POOL_SIZE 762144
  #endif
#endif

#ifndef VLPP_POOL_SIZE
  #define VLPP_POOL_SIZE 65536
#endif

#include "debug.h"
#ifdef ENABLE_STORAGE
  #include "storage.h"
  #include "settings_root.h"
#endif

#ifdef ENABLE_SCREEN
  //#include "tft.h"
  #include "menu.h"
  #include "mymenu/menu_debug.h"
  #include "mymenu/menu_system_settings.h"
  #include "menu_messages.h"
#endif
#ifdef ENABLE_REMOTE_VIEWER
  #include "remote_viewer_serial.h"
#endif
#include "project.h"

#ifdef ENABLE_PARAMETERS
  // todo: probably rename cv_input.h to something else?
  #include "cv_input.h"
#endif
#include "ParameterManager.h"

#ifdef ENABLE_CV_OUTPUT
    #include "cv_output.h"
#endif

#include "mymenu/menu_bpm.h"

//#define DEBUG_TICKS
//#define DEBUG_SEQUENCER

//void on_restart();
TransportState transport_state;

void do_tick(uint32_t ticks);

#ifdef USE_UCLOCK
  //#include <uClock.h>
#else
  //#define ATOMIC(X) noInterrupts(); X; interrupts();
  #define ATOMIC(X) X
#endif

#include "debug_console.h"

//#include "usb.h"
#include "midi/midi_pc_usb.h"

#include "midi/MidiMappings.h"
#include "midi/midi_outs.h"

#include "bpm.h"
#include "clock.h"
#include <conductor.h>
#ifdef ENABLE_ARRANGER
  #include <arranger.h>
#endif

#include "interfaces/interfaces.h"
#include "cv_gate_outs.h"

#ifdef ENABLE_USB
  #include "usb/multi_usb_handlers.h"
#endif
#if defined(ENABLE_USB) && USBHOST_T36_ENABLE_DIAGNOSTICS
  #define RECORD_USB_PHASE(phase) USBHost::setDiagnosticPhase(USBHost::DiagnosticPhase::phase)
#else
  #define RECORD_USB_PHASE(phase) do {} while (0)
#endif
#ifdef ENABLE_USBSERIAL
  #include "usb/multi_usbserial_handlers.h"
#endif

#ifdef ENABLE_EUCLIDIAN
  #include "sequencer/Euclidian.h"
  #include "outputs/output.h"
  #include "outputs/output_processor.h"
  #include "sequencer/sequencing.h"
#endif

#include "ParameterManager.h"

#include "behaviours/behaviour_manager.h"
#if defined(ENABLE_APCMINI) && defined(ENABLE_APCMINI_DISPLAY)
  #include "midi/midi_apcmini_display.h"
#endif

#include "input_keyboard.h"
#include "input_ali_controller.h"

#include "profiler.h"
#include "desktop_hooks.h"

#include "__version.h"

#ifdef ENABLE_PROFILER
  #define NUMBER_AVERAGES 1024
  uint32_t *main_loop_length_averages; //[NUMBER_AVERAGES];
  int count = 0;
#endif

//#define DEBUG_MAIN_LOOP
#ifdef DEBUG_MAIN_LOOP
  #define DEBUG_MAIN_PRINTLN(X) Serial_println(X); Serial_flush();
#else
  #define DEBUG_MAIN_PRINTLN(X) {}
#endif

// Helper function required by TimeLib to sync with the hardware RTC
time_t getTeensy3Time() {
  return Teensy3Clock.get();
}

#ifdef ENABLE_TAPTEMPO
  // todo: probably move this elsewhere?  maybe into the midihelpers library to be a 'default tapper'?
  #include "taptempo.h"
  TapTempoTracker *tapper = new TapTempoTracker();

  static void sync_internal_clock_to_tap(uint32_t observed_at_us, float estimated_bpm) {
    if (clock_mode != CLOCK_INTERNAL)
      return;
    if (estimated_bpm >= BPM_MINIMUM && estimated_bpm <= BPM_MAXIMUM)
      set_bpm(estimated_bpm);
    uClock.syncInternalClockToBeat(observed_at_us);
  }
#endif

IntervalTimer myTimer;
void checkClock();
bool take_cv_clock_tick(uint32_t &observed_at_us);

#ifdef PARAMETERS_UPDATED_IN_ISR
  IntervalTimer parameter_timer;
  void parameter_repeating_callback() {
    //if (started) {
        parameter_manager->throttled_update_cv_input__all(TIME_BETWEEN_CV_INPUT_UPDATES, false, false);
        Serial_println(F("just did parameter_manager->throttled_update_cv_input__all"));
    //}
  }
#endif

// Buffer in EXTMEM (one slow PSRAM malloc); metadata in fast DTCM
EXTMEM static char vlpp_pool[VLPP_POOL_SIZE];           // tune this size
static VLPP_ArenaBase vlpp_arena_obj(vlpp_pool, sizeof(vlpp_pool));

#ifdef MENU_ITEM_ARENA
EXTMEM static char menu_item_pool[MENU_ITEM_ARENA_POOL_SIZE];
static MenuItemArena menu_item_arena_obj(menu_item_pool, sizeof(menu_item_pool));
#endif

// Extracted from setup() into its own FLASHMEM function so that its call sites
// (and the constructors they pull in) do not contribute to setup()'s register-pressure
// analysis. This keeps setup()'s stack frame smaller, avoiding overflow during the
// deep load_loop() call chain that runs earlier in setup().
#ifdef ENABLE_SHUFFLE
  #include "sequencer/shuffle.h"
  // Each shuffle template starts as a swing, so turning a shuffle amount up swings straight away:
  // every other 16th is pushed late. (The amounts start at 0, so nothing swings until then.) A
  // project's own templates replace these when it loads.
  static void setup_shuffle_defaults() {
    const int8_t swing[] = { 0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 0, 12 };
    for (size_t i = 0; i < shuffle_pattern_wrapper.getCount(); i++)
      shuffle_pattern_wrapper.shuffle_patterns[i]->set_steps(swing, sizeof(swing));
  }
#endif

FLASHMEM __attribute__((noinline)) static void setup_parameter_inputs_phase() {
  #if defined(ENABLE_PARAMETERS) && defined(ENABLE_CV_INPUT)
  tft_print((char*)"..setup cv input..\n");
    setup_cv_input();
    Debug_printf(F("after setup_cv_input(), free RAM is %u\n"), freeRam());
  #endif

  #ifdef ENABLE_PARAMETERS
    tft_print((char*)"..setup parameter inputs..\n");
    setup_parameter_inputs();
    #ifdef DESKTOP_SIM
      desktop_setup_parameter_inputs();	// the browser's knobs (include/desktop_hooks.h)
    #endif
    setup_parameters();
    Debug_printf(F("after setup_parameters(), free RAM is %u\n"), freeRam());
  #endif
  #if defined(ENABLE_PARAMETERS) && defined(ENABLE_CV_INPUT)
    report_cv_input_summary();
  #endif
  /*#ifdef ENABLE_CV_OUTPUT
      setup_cv_output();
  #endif*/

  #ifdef ENABLE_PARAMETERS
    setup_pc_usb_pitchbend_parameter_inputs();
  #endif

  #ifdef ENABLE_CV_OUTPUT
    Wire.begin();
    // Wire.setClock(100000); // Set I2C clock to 100 khz for CV output devices
    parameter_manager->probe_i2c_devices(I2CProbeRole::CVOutput);
    report_i2c_probe(I2CProbeRole::CVOutput);

    tft_print((char*)"..setup cv output..\n");
    setup_cv_output_parameter_inputs();
    Debug_printf(F("after setup_cv_output_parameter_inputs(), free RAM is %u\n"), freeRam());

    tft_print((char*)"..strobing CV outputs..\n");
    strobe_cv_outputs();
  #endif
  #if defined(ENABLE_SCREEN) && defined(ENABLE_PARAMETERS)
    tft_print((char*)"..setup parameter menu..\n");
    setup_parameter_menu();
    Debug_printf(F("after setup_parameter_menu(), free RAM is %u\n"), freeRam());
  #endif
}

#ifndef GDB_DEBUG
//FLASHMEM 
#endif
void setup() {
  setup_psram_overclock();

  #ifdef MENU_ITEM_ARENA
    menu_item_set_arena(&menu_item_arena_obj);
    menu_item_arena_obj.begin_allocations();
  #endif

  #if defined(GDB_DEBUG) or defined(USB_MIDI16_DUAL_SERIAL)
    debug.begin(SerialUSB1);
  #endif

  Serial.begin(115200);
  Serial.setTimeout(0);
  Serial_printf(
    "Reset source: SRC_SRSR=%08lX, USB watchdog=%s\n",
    (unsigned long)SRC_SRSR,
    #if defined(ENABLE_USB_WATCHDOG)
      "enabled"
    #else
      "disabled"
    #endif
  );
  Serial_flush();
  #ifdef ENABLE_SERIAL_OUTPUT_QUEUE
    foundling::serial_output().begin();
  #endif
  #ifdef WAIT_FOR_SERIAL
    //tft_print("\nWaiting for serial connection..");
    while (!Serial);
    Serial_println(F("Connected serial!")); Serial_flush();
  #endif

  // Permanent stack-headroom sentinel.
  // "static free" = _estack - _ebss = total bytes available for the stack at link time (fixed).
  // "frame depth" = _estack - SP   = bytes already consumed by setup()'s prologue (runtime).
  // If static free is low the build script (scripts/check_stack.py) should already have warned;
  // this line ensures the number is always visible in the serial log for post-mortem analysis.
  #ifdef __arm__
  {
    extern unsigned long _estack, _ebss;
    uint32_t _sp;
    asm volatile("mov %0, sp" : "=r"(_sp));
    uint32_t static_free  = (uint32_t)&_estack - (uint32_t)&_ebss;
    uint32_t frame_depth  = (uint32_t)&_estack - _sp;
    Serial_printf("Stack: %u bytes static free, setup() frame depth %u bytes\n",
                  static_free, frame_depth);
    if (static_free < 8192)
      Serial_printf("*** WARNING: only %u bytes of stack available - likely to crash! ***\n",
                    static_free);
    else if (static_free < 16384)
      Serial_printf("*** CAUTION: stack headroom is low (%u bytes) ***\n", static_free);
    Serial_flush();
  }
  #endif
  
  if (CrashReport) {
    #ifdef WAIT_FOR_SERIAL
      while (!Serial);
    #endif
    //Serial_println("CRASHREPORT!");
    //Serial_print(CrashReport);
    /*while(Serial.available()==0);
    Serial.clear();*/
    setup_sd();
    log_crashreport();
  }
  delay(1);
  #ifdef DUMP_CRASHLOG_AT_STARTUP
    while (!Serial);
    delay(500);
    setup_sd();
    dump_crashreport_log();
  #endif

  uint32_t start_millis = millis();

  Serial_printf(F("At start of setup(), free RAM is %u\n"), freeRam()); Serial_flush();
  
  // Tell TimeLib to sync its software clock with the Teensy hardware RTC
  setSyncProvider(getTeensy3Time);

  vlpp_set_arena(&vlpp_arena_obj);   // call BEFORE sl_setup_all() / menus / etc.

  conductor = new Conductor();

  #ifdef ENABLE_ARRANGER
    arranger = new Arranger();
  #endif

  //tft_print((char*)"..USB device handler..");
  // do this first, because need to have the behaviour classes instantiated before menu, as menu wants to call back to the behaviour_subclocker behaviours..
  Serial_println(F("..USB device handler.."));
  setup_behaviour_manager();
  Serial_printf(F("after setup_behaviour_manager(), free RAM is %u\n"), freeRam());

  //Serial_println("..MIDIOutputWrapper manager..");
  //setup_midi_output_wrapper_manager();
  Serial_println(F("..MIDI matrix manager.."));
  //setup_midi_output_wrapper_manager();
  setup_midi_mapper_matrix_manager();
  Serial_printf(F("after setup_midi_mapper_matrix_manager(), free RAM is %u\n"), freeRam());

  #ifdef ENABLE_SCREEN
    //setup_tft();
    void setup_menu(bool button_pressed_state = LOW);
    setup_menu(LOW);
  #endif

  tft_print("PIO Env: " ENV_NAME "\n");
  tft_print("Git info: " COMMIT_INFO "\n");
  tft_print("Built at " __TIME__ " on " __DATE__ "\n");

  #ifdef ENABLE_CV_GATE_OUTPUT
    tft_print((char*)"Setting up CV gates..\n");
    //setup_cv_output();
    setup_gate_manager();
  #endif
  Debug_printf(F("after setup_gate_manager(), free RAM is %u\n"), freeRam());

  delay( 100 );

  /*#ifdef ENABLE_EUCLIDIAN
      tft_print("setting up EUCLIDIAN..!");
      delay(1000);
      setup_sequencer();
      output_processor->configure_sequencer(sequencer);
      #ifdef ENABLE_SCREEN
          setup_menu_euclidian(sequencer);
          setup_sequencer_menu();
          Debug_printf("after setup_sequencer_menu, free RAM is %u\n", freeRam());
      #endif
  #endif*/

  tft_print((char*)"..serial MIDI..\n");
  setup_midi_serial_devices();
  Serial_println(F("Serial ready."));   
  Debug_printf(F("after setup_midi_serial_devices(), free RAM is %u\n"), freeRam());

  tft_print((char*)"..storage..\n");
  storage::setup_sd();
  #if defined(ENABLE_USB) && USBHOST_T36_ENABLE_DIAGNOSTICS
    USBHost::beginDiagnosticProgress();
    bool usb_watchdog_reset = false;
    #if defined(ENABLE_USB_WATCHDOG)
      usb_watchdog_reset = runtime_watchdog.expired();
    #endif
    if (storage::log_usb_diagnostics_after_reset(usb_watchdog_reset)) {
      Serial_println("Previous USB diagnostics appended to usb_debug.log");
    }
  #endif
  Debug_printf(F("after setup_sd(), free RAM is %u\n"), freeRam());

  project_index.rescan();
  Serial_printf(
    F("Project index: %u saved projects found in %lu us\n"),
    project_index.count(),
    (unsigned long)project_index.last_scan_micros
  );

  #ifdef ENABLE_SHUFFLE
    setup_shuffle_defaults();
  #endif

  tft_print((char*)"..setup project..\n");
  project->setup_project();
  Debug_printf(F("after setup_project(), free RAM is %u\n"), freeRam());

  setup_parameter_inputs_phase();

  #ifdef ENABLE_SCREEN
    Serial_println(F("...starting behaviour_manager#make_menu_items...")); Serial_flush();
    tft_print((char*)"..setup behaviour menu..\n");
    behaviour_manager->create_all_behaviour_menu_items(menu);
    Serial_println(F("...finished behaviour_manager#make_menu_items...")); Serial_flush();
  #endif

  #ifdef ENABLE_STORAGE
    tft_print((char*)"...setup save tree...\n"); Serial_flush();
    debug_free_ram();
    const uint32_t saveload_setup_start = millis();
    setup_saveloadlib();
    Serial_printf(F("Session startup: saveload setup %ums\n"),
        (unsigned)(millis() - saveload_setup_start));
    parameter_manager->save_system_settings_callback = []() -> bool {
      return storage::save_system_settings();
    };
    parameter_manager->load_system_settings_callback = []() -> bool {
      return storage::load_system_settings();
    };
    const uint32_t system_settings_start = millis();
    storage::load_system_settings();
    Serial_printf(F("Session startup: system settings %ums\n"),
        (unsigned)(millis() - system_settings_start));
    debug_free_ram();
    //tft_print((char*)"Finished setting up saveloadlib!"); Serial.flush();
  #endif

  #ifdef USE_UCLOCK
    tft_print((char*)"Initialising uClock..\n");
    setup_uclock(do_tick);
    #ifdef ENABLE_TAPTEMPO
      tapper->set_tap_observation_callback(sync_internal_clock_to_tap);
    #endif
    uClock.setOnOutputPPQNEnd([](uint32_t) {
      gate_manager->update();
    });
  #else
    tft_print((char*)"..Cheap clock..\n");
    setup_cheapclock();
  #endif

  tft_print((char*)"..PC USB MIDI..\n");
  setup_pc_usb();
  Debug_printf(F("after setup_pc_usb(), free RAM is %u\n"), freeRam());
  
  #ifdef ENABLE_USB
    tft_print((char*)"..USB..");
    setup_multi_usb();
    Serial_println(F("USB ready.")); Serial_flush();
    Debug_printf(F("after setup_multi_usb(), free RAM is %u\n"), freeRam());
  #endif

  #if defined(ENABLE_TYPING_KEYBOARD) or defined(ENABLE_CONTROLLER_KEYBOARD)
    tft_print((char*)"Setting up typing keyboard..\n"); Serial_flush();
    setup_typing_keyboard();
  #endif

  #ifdef ENABLE_USBSERIAL
    tft_print((char*)"..USBSerial..");
    setup_multi_usbserial();
    Serial_println(F("USBSerial ready.")); Serial_flush();
    Debug_printf(F("after setup_multi_usbserial(), free RAM is %u\n"), freeRam());
  #endif

  Serial_println(F("Arduino ready.")); Serial_flush();
  #ifdef ENABLE_SCREEN
    tft_print((char*)"Ready to start menu!"); 
    //tft_clear();

    Serial_println(F("About to init menu..")); Serial_flush();
    const uint32_t menu_start = millis();
    menu->start();
    Serial_printf(F("Session startup: menu start %ums\n"),
        (unsigned)(millis() - menu_start));
    Debug_printf(F("after menu->start(), free RAM is %u\n"), freeRam());
    //tft_start();

    menu->setup_quickjump();

    setup_debug_menu();
    Debug_printf(F("after setup_debug_menu(), free RAM is %u\n"), freeRam());
    #ifdef ENABLE_STORAGE
      setup_system_settings_menu();
    #endif
    Debug_printf(F("after setup_system_settings_menu(), free RAM is %u\n"), freeRam());

    menu->select_page(0);
  #endif

  #ifdef ENABLE_PROFILER
    Serial_printf("Allocating array for profiler");
    main_loop_length_averages = malloc(sizeof(uint32_t)*NUMBER_AVERAGES);
  #endif

  Serial_println(F("Finished setup()!"));
  Serial_printf(F("at end of setup(), free RAM is %u\n"), freeRam());

  
  // After setup, check usage:
  Serial_printf("vlpp arena: %u / %u bytes\n",
                vlpp_arena_obj.bytes_used(), vlpp_arena_obj.capacity);


  #ifdef ENABLE_SCREEN
    snprintf(menu->last_message, MENU_C_MAX, "started up, %uK RAM2 free, %uK EXT free", freeRam()/1024, freeExtRam()/1024);
  #endif

  // Re-apply project at end of setup: this runs load + behaviour notification
  // after all major systems are initialized, so migration/save-back paths can
  // execute with a fully ready save tree.
  #ifdef ENABLE_SD
    // everything but the system settings as it is now, before any project has loaded: a new song starts from it
    capture_project_baseline();
  #endif

  const uint32_t project_load_start = millis();
  project->loadProjectNumber(project->current_project_number);
  Serial_printf(F("Session startup: project load %ums\n"),
      (unsigned)(millis() - project_load_start));

  #ifdef USE_UCLOCK
    Serial_println("Starting uClock..."); Serial_flush();
    clock_start();
    Serial_println("Started uClock!"); Serial_flush();
  #endif

  debug_free_ram();
  
  #ifdef ENABLE_SCREEN
    #ifdef PIN_BUTTON_A
      pushButtonA.resetStateChange();
    #endif
    #ifdef PIN_BUTTON_B
      pushButtonB.resetStateChange();
    #endif
    #ifdef PIN_BUTTON_C
      pushButtonC.resetStateChange();
    #endif
  #endif
  
  tft_print("Setup (minus waiting 2.5 seconds for USB setup) took ");
  tft_print(String(millis()-start_millis-2500).c_str());
  tft_print("ms\n");

  #ifdef ENABLE_SCREEN
    char startup[20];
    snprintf(startup, sizeof(startup), "Startup took %lums", (uint32_t)millis()-start_millis-2500);
    messages_log_add(startup);

    message_flash(startup, "Startup", GREEN);
  #endif

  Serial_println("Finished setup()!");

  #ifdef ENABLE_CLOCK_INPUT_CV
    myTimer.begin(checkClock, 250); 
  #endif

  #ifdef PARAMETERS_UPDATED_IN_ISR
    parameter_timer.begin(parameter_repeating_callback, 250); //TIME_BETWEEN_CV_INPUT_UPDATES/1000.0);
  #endif

  #if defined(ENABLE_USB_WATCHDOG)
    WDT_timings_t watchdog_config;
    watchdog_config.timeout = 8;
    runtime_watchdog.begin(watchdog_config);
  #endif

  #ifdef MENU_ITEM_ARENA
    menu_item_arena_obj.close_allocations();
    Serial_printf("MenuItem arena: %lu/%lu bytes used, peak %lu, %lu allocations, %lu heap fallbacks (%lu bytes)\n",
                  (unsigned long)menu_item_arena_obj.bytes_used(),
                  (unsigned long)menu_item_arena_obj.bytes_capacity(),
                  (unsigned long)menu_item_arena_obj.peak_bytes_used(),
                  (unsigned long)menu_item_arena_obj.allocation_count(),
                  (unsigned long)menu_item_arena_obj.heap_fallback_count(),
                  (unsigned long)menu_item_arena_obj.heap_fallback_bytes());
  #endif

  // passes true so that value is recounted
  Serial_printf("Free extRAM at boot: %i bytes\n", freeExtRam(true));
}

//long loop_counter = 0;

#if defined(USE_UCLOCK) && defined(UCLOCK_ENABLE_TRACE)
bool uclock_trace_output_enabled = false;

static const char *uclock_trace_event_name(uint8_t type) {
  using TraceType = umodular::clock::uClockClass;
  switch (type) {
    case TraceType::TRACE_START: return "start";
    case TraceType::TRACE_EXTERNAL_PULSE: return "external_pulse";
    case TraceType::TRACE_EXTERNAL_TIMING_DELTA: return "external_timing_delta";
    case TraceType::TRACE_PHASE_ERROR: return "phase_error";
    case TraceType::TRACE_PHASE_LOCK: return "phase_lock";
    case TraceType::TRACE_TEMPO_CHANGE: return "tempo_change";
    case TraceType::TRACE_STEP_FIRE: return "step_fire";
    case TraceType::TRACE_STEP_PHASE_DIVERGED: return "step_phase_diverged";
    case TraceType::TRACE_SHUFFLE_CHANGE: return "shuffle_change";
    case TraceType::TRACE_SHUFFLE_STATE: return "shuffle_state";
    case TraceType::TRACE_INTERNAL_REENTRY: return "internal_reentry";
    case TraceType::TRACE_EXTERNAL_REENTRY: return "external_reentry";
    case TraceType::TRACE_EXTERNAL_STALLED: return "external_stalled";
    case TraceType::TRACE_EXTERNAL_RESUMED: return "external_resumed";
    case TraceType::TRACE_EXTERNAL_CATCH_UP: return "external_catch_up";
    case TraceType::TRACE_INVALID_STATE: return "invalid_state";
    default: return "unknown";
  }
}

static void drain_uclock_trace() {
  if (!uclock_trace_output_enabled)
    return;

  umodular::clock::uClockClass::TraceEvent event;
  for (uint8_t count = 0; count < 8 && uClock.popTraceEvent(event); count++) {
    Serial_printf(
      "UCLOCK,%lu,%s,tick=%lu,int=%lu,ext=%lu,track=%u,step=%lu,mc=%u,ms=%u,sh=%d,target=%d,value=%ld,state=%u,depth=%u,dropped=%lu\n",
      (unsigned long)event.timestamp_us,
      uclock_trace_event_name(event.type),
      (unsigned long)event.tick,
      (unsigned long)event.int_clock_tick,
      (unsigned long)event.ext_clock_tick,
      (unsigned int)event.track,
      (unsigned long)event.step,
      (unsigned int)event.mod_clock_counter,
      (unsigned int)event.mod_step_counter,
      (int)event.shuffle_value,
      (int)event.shuffle_target,
      (long)event.value,
      (unsigned int)event.clock_state,
      (unsigned int)event.handler_depth,
      (unsigned long)uClock.getTraceDroppedCount());
  }
}
#endif


// -----------------------------------------------------------------------------
// 
// -----------------------------------------------------------------------------
void loop() {
  RECORD_USB_PHASE(SerialIO);
  #ifdef ENABLE_SERIAL_OUTPUT_QUEUE
    foundling::serial_output().drain();
  #endif
  //ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
  {
    if (Serial.getReadError() || Serial.getWriteError()) {
        Serial.end();
        Serial.clearReadError(); Serial.clearWriteError();
        Serial.begin(115200);
        Serial.setTimeout(0);
    }
  }

  #ifdef ENABLE_REMOTE_VIEWER
    read_viewer_serial();
  #endif
  update_serial();

  #if defined(USE_UCLOCK) && defined(UCLOCK_ENABLE_TRACE)
    drain_uclock_trace();
  #endif
  RECORD_USB_PHASE(Loop);

  #if defined(ENABLE_TYPING_KEYBOARD) or defined(ENABLE_CONTROLLER_KEYBOARD)
    if (debug_stress_scene_load && ticks % 6 == 1)  {
      RECORD_USB_PHASE(MenuInputs);
      OnPress(':');
      OnPress('L');
      OnPress('J');
      OnPress('K');
      OnPress('L');
      OnPress('J');
      OnPress('K');
      OnPress(':');
      RECORD_USB_PHASE(Loop);
    }
  #endif

  //#ifdef ENABLE_PROFILER
    uint32_t start_loop_micros_stamp = micros();
  //#endif
  //bool debug = true;
  if (debug_flag) { Serial_println(F("start of loop!")); Serial_flush(); }

  #ifdef DEBUG_LED
    static int loop_counter;
    static bool lit = false;
    loop_counter++;
    if (loop_counter%1000000==0) {
      digitalWrite(LED_BUILTIN, lit);
      lit = !lit;
      //Serial_println(F("100000th loop()"));
    }
  #endif

  #ifdef ENABLE_USB
    if (debug_flag) { Serial_println(F("about to Usb.Task()")); Serial_flush(); }
    RECORD_USB_PHASE(USBTask);
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) 
    {
      Usb.Task();
    }
    RECORD_USB_PHASE(Loop);
    if (debug_flag) { Serial_println(F("just did Usb.Task()")); Serial_flush(); }
  #endif
  //static unsigned long last_ticked_at_micros = 0;

  #ifdef ENABLE_PC_USB_MIDI
    // Bound device-MIDI latency before the expensive UI/CV/behaviour work.
    RECORD_USB_PHASE(PCUSBRead);
    read_usb_from_computer();
    RECORD_USB_PHASE(Loop);
  #endif

  RECORD_USB_PHASE(ClockUpdate);
  bool ticked = false;
  //ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
  {
    #ifdef ENABLE_CLOCK_INPUT_CV
      uint32_t cv_clock_observed_at_us = 0;
      bool cv_clock_received = false;
      RECORD_USB_PHASE(CVClock);
      ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        cv_clock_received = take_cv_clock_tick(cv_clock_observed_at_us);
      }
      if (cv_clock_received)
        clock_receive_external_pulse_at(CLOCK_EXTERNAL_CV, cv_clock_observed_at_us);
      RECORD_USB_PHASE(ClockUpdate);
    #endif

    if (debug_flag) { Serial_println(F("about to update_clock_ticks")); Serial_flush(); }
    RECORD_USB_PHASE(ClockTicks);
    ticked = update_clock_ticks();
    RECORD_USB_PHASE(ClockUpdate);
    if (debug_flag) { Serial_println(F("just did update_clock_ticks")); Serial_flush(); }

    #ifdef USE_UCLOCK
      // do_tick is called from interrupt via uClock, so we don't need to do it manually here
      // do, however, tell the menu to update stuff if a new tick has happend
    #else
      if ( playing && ticked ) {
        if (debug_flag) { Serial_println(F("about to do_tick")); Serial_flush(); }
        do_tick(ticks);
        if (debug_flag) { Serial_println(F("just did do_tick")); Serial_flush(); }

        last_ticked_at_micros = micros();
      }
    #endif
    #ifdef ENABLE_SCREEN
      if (playing && ticked) {
          if (debug_flag) { Serial_println(F("about to menu->update_ticks")); Serial_flush(); }
          RECORD_USB_PHASE(MenuTicks);
          menu->update_ticks(ticks);
          RECORD_USB_PHASE(ClockUpdate);
          if (debug_flag) { Serial_println(F("just did menu->update_ticks")); Serial_flush(); }
      }
    #endif
  }
  RECORD_USB_PHASE(Loop);

  // a project queued for the next phrase: prepares one clip per pass, or switches when it's time.
  // Before the queued snapshot load, so a snapshot queued at the phrase goes to the new project.
  project->loop_queued_load();

  int queued_scene_project = 0;
  uint8_t queued_scene_number = 0;
  if (storage::take_queued_scene_load(queued_scene_project, queued_scene_number)
      && queued_scene_project == project->current_project_number) {
    project->load_scene(queued_scene_number);
  }
  #ifdef ENABLE_SESSION
    session_loop();
  #endif

  if (!playing || (clock_mode!=CLOCK_INTERNAL || ticked) || (micros() + average_loop_micros) < (last_ticked_at_micros + micros_per_tick)) {
    // hmm actually if we just ticked then we potentially have MORE time to work with than if we havent just ticked..!
    #ifdef ENABLE_SCREEN
      ///Serial_println("going into menu->display and then pausing 1000ms: "); Serial_flush();
      static unsigned long last_drawn;
      // bool screen_was_drawn = false;      //ATOMIC_BLOCK(ATOMIC_RESTORESTATE) 
      {
        if (debug_flag) { Serial_println(F("about to menu->update_inputs")); Serial_flush(); }
        #ifdef ENABLE_REMOTE_VIEWER
        RECORD_USB_PHASE(ViewerCommands);
        dispatch_viewer_commands();
        RECORD_USB_PHASE(Loop);
        #endif
        static bool first_run = true;
        if (!first_run) {
          RECORD_USB_PHASE(MenuInputs);
          menu->update_inputs();
          RECORD_USB_PHASE(Loop);
        }
        first_run = false;
        if (debug_flag) { Serial_println(F("just did menu->update_inputs")); Serial_flush(); }
      }
      if (/*(ticked && is_bpm_on_beat(ticks)) || */millis() - last_drawn > MENU_MS_BETWEEN_REDRAW) {
        //long before_display = millis();
        if (debug_flag) { Serial_println(F("about to menu->display")); Serial_flush(); }
        if (debug_flag) menu->debug = true;
        //ATOMIC_BLOCK(ATOMIC_RESTORESTATE) 
        {
          RECORD_USB_PHASE(MenuDisplay);
          menu->display(); //update(ticks);
          RECORD_USB_PHASE(Loop);
          if (debug_flag) { Serial_println(F("just did menu->display")); Serial_flush(); }
          //Serial_printf("display() took %ums..", millis()-before_display);
          last_drawn = millis();
          // screen_was_drawn = true;
        }
      }
      //delay(1000); Serial_println("exiting sleep after menu->display"); Serial_flush();
    #endif


    #ifndef PARAMETERS_UPDATED_IN_ISR
      //ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
      {
        //if (!screen_was_drawn) {
          //__disable_irq();
          //parameter_manager->throttled_update_cv_inputs(TIME_BETWEEN_CV_INPUT_UPDATES);
          if (debug_flag) { Serial_println(F("about to parameter_manager->throttled_update_cv_input__all")); Serial_flush(); }
          RECORD_USB_PHASE(CVInputs);
          parameter_manager->throttled_update_cv_input__all(TIME_BETWEEN_CV_INPUT_UPDATES, false, false);
          RECORD_USB_PHASE(Loop);
          if (debug_flag) { Serial_println(F("just did parameter_manager->throttled_update_cv_input__all")); Serial_flush(); }
          //__enable_irq();                              
        //}
        if (!playing) {
          //parameter_manager->update_mixers();
        }
      }
    #endif
  }

  // only update from main loop if we're paused, so that we can still see effect of manual updating of gates etc
  //ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
  {
    if (!playing) {
      if (debug_flag) { Serial_println(F("about to gate_manager->update();")); Serial_flush(); }
      RECORD_USB_PHASE(GateUpdate);
      gate_manager->update(); 
      RECORD_USB_PHASE(Loop);
      if (debug_flag) { Serial_println(F("just did gate_manager->update();")); Serial_flush(); }
    }
  }

  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) 
  {
    if (debug_flag) { Serial_println(F("about to behaviour_manager->do_reads()..")); Serial_flush(); }
    RECORD_USB_PHASE(BehaviourReads);
    behaviour_manager->do_reads();
    RECORD_USB_PHASE(Loop);
    if (debug_flag) { Serial_println(F("just did behaviour_manager->do_reads()")); Serial_flush(); }
  }

  ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
  { 
    if (debug_flag) { Serial_println(F("about to behaviour_manager->do_loops()..")); Serial_flush(); }
    RECORD_USB_PHASE(BehaviourLoops);
    behaviour_manager->do_loops();
    RECORD_USB_PHASE(Loop);
    if (debug_flag) { Serial_println(F("just did behaviour_manager->do_loops()")); Serial_flush(); }
  }

  #if defined(ENABLE_APCMINI) && defined(ENABLE_APCMINI_DISPLAY)
    RECORD_USB_PHASE(APCDisplay);
    apcdisplay_flush_pending();
    RECORD_USB_PHASE(Loop);
  #endif

  #ifdef ENABLE_TAPTEMPO
    // do tap tempo update 
    RECORD_USB_PHASE(TapTempo);
    tapper->clock_tempo_update();
    RECORD_USB_PHASE(Loop);
    //if (ticked)
    //  tapper->tick(ticks);
  #endif

  #ifdef ENABLE_USB
    //ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
    {
      if (debug_flag) { Serial_println(F("about to update_usb_midi_device_connections();..")); Serial_flush(); }
      RECORD_USB_PHASE(MIDIReconnect);
      update_usb_midi_device_connections();
      RECORD_USB_PHASE(Loop);
      if (debug_flag) { Serial_println(F("just did update_usb_midi_device_connections();..")); Serial_flush(); }
      #ifdef ENABLE_USBSERIAL
        if (debug_flag) { Serial_println(F("about to update_usbserial_device_connections();..")); Serial_flush(); }
        RECORD_USB_PHASE(SerialReconnect);
        update_usbserial_device_connections();
        RECORD_USB_PHASE(Loop);
        if (debug_flag) { Serial_println(F("just did update_usbserial_device_connections();..")); Serial_flush(); }
      #endif 
      //Serial_println("finished calling update_usb_xxx_device_connections.."); Serial_flush();
      //read_midi_usb_devices();
    }

    //ATOMIC_BLOCK(ATOMIC_RESTORESTATE) 
    {
      if (debug_flag) { Serial_println(F("about to read_usb_from_computer();..")); Serial_flush(); }
      // we do this again here because it reduces latency; i have AI's assurance that it should not cause any problems (lol)
      RECORD_USB_PHASE(PCUSBRead);
      read_usb_from_computer();
      RECORD_USB_PHASE(Loop);
      if (debug_flag) { Serial_println(F("just did read_usb_from_computer();..")); Serial_flush(); }
    }
  #endif

  #if defined(ENABLE_TYPING_KEYBOARD) or defined(ENABLE_CONTROLLER_KEYBOARD)
    // process any events that are waiting from the usb keyboard handler
    if (debug_flag) { Serial_println(F("about to process_key_buffer();..")); Serial_flush(); }
    RECORD_USB_PHASE(Keyboard);
    process_key_buffer();
    RECORD_USB_PHASE(Loop);
    if (debug_flag) { Serial_println(F("just did process_key_buffer();..")); Serial_flush(); }
  #endif

  #ifdef ENABLE_PROFILER
    main_loop_length_averages[count++] = micros() - start_loop_micros_stamp;
    uint32_t accumulator = 0;
    for (unsigned int i = 0 ; i < NUMBER_AVERAGES ; i++) {
      accumulator += main_loop_length_averages[i];
    }
    average_loop_micros = accumulator / NUMBER_AVERAGES;
    //Serial_printf("average_loop_micros got %u from accumulator %u divided by %i", average_loop_micros,  accumulator, NUMBER_AVERAGES);
    if (count>=NUMBER_AVERAGES) count = 0;
  #else
    average_loop_micros = micros() - start_loop_micros_stamp;
  #endif
  if(debug_flag) { Serial_println(F("reached end of loop()!")); Serial_flush(); }

  RECORD_USB_PHASE(LoopComplete);
  #if defined(ENABLE_USB_WATCHDOG)
    runtime_watchdog.feed();
  #endif
}

// (should be) called inside interrupt
void do_tick(uint32_t in_ticks) {
  uint32_t start_time = micros();
  //ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {

  // bool debug = debug_flag;
  /*#ifdef DEBUG_TICKS
      unsigned int delta = millis()-last_ticked_at_micros;

      Serial_print(ticks);
      Serial_print(F(":\tTicked with delta\t"));
      Serial_print(delta);
      Serial_print(F("!\t(ms_per_tick is "));
      Serial_print(ms_per_tick);
      Serial_print(F(") sending clock for [ "));
  #endif*/
  //Serial_println("ticked");

  // Safety guard: uClock's ISR fires do_tick() from interrupt even when the
  // sequencer should be paused (e.g. waiting for external clock).  Bail out
  // early so no sequencer state is advanced until playing is actually true.
  if (!playing)
    return;

  static uint32_t last_processed_tick = -1337;
  if (last_processed_tick == in_ticks) {
    //if (debug) { 
      Serial_println(F("do_tick(): already done this tick, returning")); Serial_flush(); 
      Serial_printf("do_tick(): already processed tick %u, returning\n", in_ticks);
    //}
    return;   // already did this tick
  }

  ::ticks = in_ticks;

  // static uint32_t last_ticked_at_millis = millis();
  // // Serial.printf("- do_tick(): received tick %u at %u\t(interval was %u)\n", in_ticks, millis(), millis() - last_ticked_at_millis);
  // last_ticked_at_millis = millis();

  // original restart check+code went here? -- seems like better timing with bamble etc when call this here
  if (is_restart_on_next_bar() && is_bpm_on_bar(ticks)) {
    DEBUG_MAIN_PRINTLN(F("do_tick(): about to global_on_restart"));
    global_on_restart();
    set_restart_on_next_bar(false);
    // global_on_restart() called clock_reset() which set ::ticks=0.
    // Sync in_ticks so that all downstream calls (do_ticks, do_pre_clock, etc.)
    // use tick 0, not the old bar-boundary tick N.
    // last_processed_tick is updated to in_ticks at the bottom of do_tick(), so
    // it will be set to 0 there — naturally blocking the redundant uClock do_tick(0).
    in_ticks = ::ticks;
  }

  // if (is_bpm_on_sixteenth(ticks)) {
  //   Serial.printf("\n--- step %u \t(tick %u) ---\n", BPM_CURRENT_STEP_OF_PHRASE, ticks);
  // }

  if (is_bpm_on_phrase(ticks)) {
    DEBUG_MAIN_PRINTLN(F("do_tick(): about to project.on_phrase()"));
    project->on_phrase(BPM_CURRENT_PHRASE);
    #ifdef ENABLE_USB
      behaviour_manager->do_phrase(BPM_CURRENT_PHRASE);   //TODO: which of these is actually doing the work??
    #endif
  }
  if (is_bpm_on_bar(ticks)) {
    //project.on_bar(BPM_CURRENT_BAR_OF_PHRASE);
    DEBUG_MAIN_PRINTLN(F("do_tick(): about to behaviour_manager->do_bar()"));
    behaviour_manager->do_bar(BPM_CURRENT_BAR_OF_PHRASE);
    DEBUG_MAIN_PRINTLN(F("do_tick(): just did behaviour_manager->do_bar()"));
  } else if (is_bpm_on_phrase(ticks+1)) {
    behaviour_manager->do_end_phrase_pre_clock(BPM_CURRENT_PHRASE);
  }
  if (is_bpm_on_phrase(ticks + PROJECT_SWITCH_TICKS_EARLY)) {
    project->on_phrase_ending_tick();     // only raises a flag: the main loop switches a queued project
  }

  DEBUG_MAIN_PRINTLN(F("do_tick(): about to behaviour_manager->do_pre_clock()"));
  behaviour_manager->do_pre_clock(in_ticks);
  DEBUG_MAIN_PRINTLN(F("do_tick(): just did behaviour_manager->do_pre_clock()"));

  // midi_loop_track.process_tick() is now called via behaviour_manager->do_ticks() below

  // drone / machinegun works when do_end_bar here !
  // do this after everything else because of problems with machinegun mode..?
  if (is_bpm_on_beat(ticks+1)) {
    DEBUG_MAIN_PRINTLN(F("do_tick(): about to behaviour_manager->do_end_beat()"));
    behaviour_manager->do_end_beat(BPM_CURRENT_BEAT);
    DEBUG_MAIN_PRINTLN(F("do_tick(): just did behaviour_manager->do_end_beat()"));
    if (is_bpm_on_bar(ticks+1)) {
      DEBUG_MAIN_PRINTLN(F("do_tick(): about to behaviour_manager->do_end_bar()"));
      behaviour_manager->do_end_bar(restart_on_next_bar ? -1 : BPM_CURRENT_BAR_OF_PHRASE);
      DEBUG_MAIN_PRINTLN(F("do_tick(): just did behaviour_manager->do_end_bar()"));
      if (is_bpm_on_phrase(ticks+1)) {
        DEBUG_MAIN_PRINTLN(F("do_tick(): about to behaviour_manager->do_end_phrase()"));
        behaviour_manager->do_end_phrase(BPM_CURRENT_PHRASE);
        DEBUG_MAIN_PRINTLN(F("do_tick(): just did behaviour_manager->do_end_phrase()"));
      }
    } 
  }

  #ifdef ENABLE_DRUM_LOOPER
    drums_loop_track.process_tick(ticks);
  #endif

  DEBUG_MAIN_PRINTLN(F("in do_tick() about to behaviour_manager->send_clocks()"));
  behaviour_manager->send_clocks();
  DEBUG_MAIN_PRINTLN(F("in do_tick() just did behaviour_manager->send_clocks()"));

  // done doesn't end properly for usb behaviours if do_end_bar here!

  /*#ifdef ENABLE_CV_OUTPUT
    if (debug) {DEBUG_MAIN_PRINTLN(F("in do_tick() about to update_cv_outs()")); Serial_flush(); }
    //ATOMIC_BLOCK(ATOMIC_RESTORESTATE) 
    {
      update_cv_outs(in_ticks);
    //}
    if (debug) { DEBUG_MAIN_PRINTLN(F("in do_tick() just did update_cv_outs()")); Serial_flush(); }
    //ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
      gate_manager->update(); 
    }
  #endif*/

  DEBUG_MAIN_PRINTLN(F("in do_tick() about to behaviour_manager->do_ticks()"));
  parameter_manager->tick_sh();
  behaviour_manager->do_ticks(in_ticks);
  DEBUG_MAIN_PRINTLN(F("in do_tick() just did behaviour_manager->do_ticks()"));

  //parameter_manager->update_mixers();

  /*
  // done doesn't end properly for usb behaviours if do_end_bar here!
  // do this after everything else because of problems with machinegun mode..?
  if (is_bpm_on_bar(ticks+1)) {
    behaviour_manager->do_end_bar(BPM_CURRENT_BAR_OF_PHRASE);
    if (is_bpm_on_phrase(ticks+1)) {
      behaviour_manager->do_end_phrase(BPM_CURRENT_PHRASE);
    }
  }*/

  /*#ifdef ENABLE_USB2
    if (is_bpm_on_phrase(ticks+1)) {
      behaviour_manager->do_phrase(BPM_CURRENT_PHRASE+1);   //TODO: which of these is actually doing the work??
    }
  #endif*/

  #ifdef DEBUG_TICKS
    Serial_println(F(" ]"));
  #endif 

  if (parameter_manager->pending_calibration()) {
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
      parameter_manager->process_calibration();
    }
  }

  #ifdef ENABLE_CLOCK_INPUT_CV
    // update the menus with ticks if we're in external clock mode, since otherwise doesn't get called often enough?
    if (clock_mode==CLOCK_EXTERNAL_CV)
      menu->update_ticks(ticks);
  #endif

  //last_processed_tick = ticks;
  //ticks++;
  //last_ticked_at_micros = millis();
  //single_step = false;
  //}
  uint32_t time_to_tick = micros() - start_time;
  if (time_to_tick>=micros_per_tick)
    Serial_printf("WARNING: Took %uus to tick on tick %i, needs to be <%3.3fus!\n", time_to_tick, ticks, micros_per_tick);

  last_processed_tick = in_ticks;
}
