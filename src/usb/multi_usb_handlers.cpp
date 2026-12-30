#include "Config.h"

#include "clock.h"
#include "bpm.h"
#include "debug.h"
#include "behaviours/behaviour_manager.h"
#include "interfaces/interfaces.h"
#include "midi/midi_mapper_matrix_manager.h"
#include "system_settings.h"

static void release_generated_outputs() {
  behaviour_manager->release_outputs();
  if (midi_matrix_manager != nullptr)
    midi_matrix_manager->stop_all_notes();
  if (gate_manager != nullptr)
    gate_manager->stop_all_gates();
}

// How long the last restart took, for report_restart_timing() to print from the main loop. A
// restart runs inside the clock interrupt: if it takes longer than two of uClock's ticks, the
// interrupts in between are lost, and Penfield falls behind.
static volatile uint32_t last_restart_micros = 0;
static volatile bool restart_timing_pending = false;

// Where the time went, for the same report: each step, and the slowest behaviours' on_restart()
struct RestartTiming {
  uint32_t release_behaviours_us = 0;
  uint32_t release_matrix_us = 0;
  uint32_t release_gates_us = 0;
  uint32_t clock_reset_us = 0;
  uint32_t behaviours_us = 0;
  uint16_t matrix_notes = 0;
  uint8_t matrix_targets_stopped = 0;
  uint8_t matrix_targets = 0;
  static const uint8_t SLOWEST = 6;
  // the slowest few of something, with their names, and for matrix targets how many notes they had sounding
  struct Slowest {
    const char *label[SLOWEST] = {};
    uint32_t us[SLOWEST] = {};
    int16_t notes[SLOWEST] = { -1, -1, -1, -1, -1, -1 };

    void note(
      const char *name,
      uint32_t time_us,
      int16_t notes_sounding = -1
    ) {
      for (uint8_t i = 0; i < SLOWEST; i++) {
        if (time_us <= us[i])
          continue;
        for (uint8_t j = SLOWEST - 1; j > i; j--) {
          us[j] = us[j - 1];
          label[j] = label[j - 1];
          notes[j] = notes[j - 1];
        }
        us[i] = time_us;
        label[i] = name;
        notes[i] = notes_sounding;
        return;
      }
    }

    void print(const char *heading) {
      for (uint8_t i = 0; i < SLOWEST; i++) {
        if (label[i] == nullptr)
          continue;
        if (notes[i] < 0) {
          Serial_printf("    %s %s: %lu us\n", heading, label[i], (unsigned long)us[i]);
          continue;
        }
        Serial_printf(
          "    %s %s: %lu us, %i notes sounding\n",
          heading,
          label[i],
          (unsigned long)us[i],
          notes[i]
        );
      }
    }
  };
  Slowest targets;
  Slowest behaviours;
};
static RestartTiming restart_timing;

// How many notes the matrix has sounding on one target: the notes a restart has to release there
static int16_t count_matrix_notes_for_target(target_id_t target) {
  int16_t count = 0;
  for (uint16_t index = 0; index < MIDI_CONNECTION_NOTE_CAPACITY; index++) {
    const MIDIConnectionNoteState::entry_t &entry = midi_matrix_manager->active_connection_notes.entries[index];
    if (entry.occupied && entry.target_id == target)
      count++;
  }
  return count;
}

// call this when global clock should be reset
// todo: should probably move this elsewhere..?
void global_on_restart() {
  const uint32_t started = micros();
  restart_timing = RestartTiming();

  // release_generated_outputs(), timed in its two parts
  behaviour_manager->release_outputs();
  uint32_t step_started = micros();
  restart_timing.release_behaviours_us = step_started - started;
  // the MIDI matrix, a target at a time. Only targets that something feeds get the blanket stop:
  // an unconnected one can't have notes from the matrix, and stopping it can take milliseconds
  if (midi_matrix_manager != nullptr) {
    restart_timing.matrix_targets = midi_matrix_manager->targets_count;
    for (target_id_t target = 0; target < midi_matrix_manager->targets_count; target++) {
      const int16_t notes_sounding = count_matrix_notes_for_target(target);
      restart_timing.matrix_notes += notes_sounding;
      const uint32_t target_started = micros();
      if (!midi_matrix_manager->target_has_connections(target)) {
        midi_matrix_manager->release_connection_notes(-1, target);
        continue;
      }
      restart_timing.matrix_targets_stopped++;
      midi_matrix_manager->stop_all_notes_for_target(target, false);
      restart_timing.targets.note(
        midi_matrix_manager->targets[target].wrapper->label,
        micros() - target_started,
        notes_sounding
      );
    }
  }
  restart_timing.release_matrix_us = micros() - step_started;
  step_started = micros();
  if (gate_manager != nullptr)
    gate_manager->stop_all_gates();
  restart_timing.release_gates_us = micros() - step_started;

  set_restart_on_next_bar(false);

  Serial_println(F("on_restart()==>"));

  step_started = micros();
  clock_reset();
  //interrupts();
  last_processed_tick = -1;
  restart_timing.clock_reset_us = micros() - step_started;
  
  //send_midi_serial_stop_start();

  // behaviour_manager->on_restart(), timing each behaviour
  step_started = micros();
  for (auto* behaviour : *behaviour_manager->behaviours) {
    if (behaviour == nullptr)
      continue;
    const uint32_t behaviour_started = micros();
    behaviour->on_restart();
    restart_timing.behaviours.note(behaviour->get_label(), micros() - behaviour_started);
  }
  restart_timing.behaviours_us = micros() - step_started;

  Serial_println(F("<==on_restart()"));

  last_restart_micros = micros() - started;
  restart_timing_pending = true;
}

// From the main loop: how long the last restart held up the clock, against a clock tick's length.
// Longer than two ticks, and the clock interrupt loses ticks: Penfield falls behind.
void report_restart_timing() {
  if (!restart_timing_pending)
    return;
  restart_timing_pending = false;
  const uint32_t tick_micros = (uint32_t)(60000000.0f / bpm_current / 96.0f);   // uClock's output ticks
  Serial_printf(
    "Restart took %lu us: %lu.%02lu of a clock tick (%lu us at %.1f BPM)\n",
    (unsigned long)last_restart_micros,
    (unsigned long)(last_restart_micros / tick_micros),
    (unsigned long)((last_restart_micros % tick_micros) * 100 / tick_micros),
    (unsigned long)tick_micros,
    bpm_current
  );
  Serial_printf(
    "  releasing notes: behaviours %lu us, MIDI matrix %lu us (%u notes; stopped %u connected targets of %u), gates %lu us; clock reset %lu us; behaviours' on_restart %lu us\n",
    (unsigned long)restart_timing.release_behaviours_us,
    (unsigned long)restart_timing.release_matrix_us,
    (unsigned)restart_timing.matrix_notes,
    (unsigned)restart_timing.matrix_targets_stopped,
    (unsigned)restart_timing.matrix_targets,
    (unsigned long)restart_timing.release_gates_us,
    (unsigned long)restart_timing.clock_reset_us,
    (unsigned long)restart_timing.behaviours_us
  );
  restart_timing.targets.print("matrix target");
  restart_timing.behaviours.print("on_restart");
}

void global_on_stop() {
  if (system_settings.isReleaseOutputsOnMidiStop())
    release_generated_outputs();
}

void global_on_external_clock_stall(bool stalled) {
  if (stalled && system_settings.isReleaseOutputsOnExternalClockLoss())
    release_generated_outputs();
}

#ifdef ENABLE_USB

#include "midi/midi_outs.h"
#include "usb/multi_usb_handlers.h"
#include "tft.h"
#include <util/atomic.h>

/*
usb_midi_device[0] is 1C75:0288 aka Arturia:Arturia KeyStep 32
usb_midi_device[1] is 2886:800B aka The Tyrell Corporation:Bambleweeny57
usb_midi_device[2] is 1C75:0206 aka Arturia:Arturia BeatStep
usb_midi_device[3] is 09E8:0028 aka AKAI PROFESSIONAL,LP:APC MINI       
usb_midi_device[4] is 09E8:006B aka Akai:Akai MPK49
*/

USBHost Usb;
USBHub hub1(Usb);
USBHub hub2(Usb);
USBHub hub3(Usb);
USBHub hub4(Usb);
use_MIDIDevice_BigBuffer midi01(Usb);
use_MIDIDevice_BigBuffer midi02(Usb);
use_MIDIDevice_BigBuffer midi03(Usb);
use_MIDIDevice_BigBuffer midi04(Usb);
use_MIDIDevice_BigBuffer midi05(Usb);
use_MIDIDevice_BigBuffer midi06(Usb);
use_MIDIDevice_BigBuffer midi07(Usb);
use_MIDIDevice_BigBuffer midi08(Usb);
use_MIDIDevice_BigBuffer midi09(Usb);
use_MIDIDevice_BigBuffer midi10(Usb);
use_MIDIDevice_BigBuffer midi11(Usb);
use_MIDIDevice_BigBuffer midi12(Usb);
// use_MIDIDevice_BigBuffer midi13(Usb);
// use_MIDIDevice_BigBuffer midi14(Usb);
// use_MIDIDevice_BigBuffer midi15(Usb);
// use_MIDIDevice_BigBuffer midi16(Usb);

/*MIDIDevice_BigBuffer * usb_midi_device[NUM_USB_MIDI_DEVICES] = {
  &midi01, &midi02, &midi03, &midi04, &midi05, &midi06, &midi07, &midi08,
};*/

usb_midi_slot usb_midi_slots[NUM_USB_MIDI_DEVICES] = {
  { 0x00, 0x00, 0x0000, &midi01, nullptr },
  { 0x00, 0x00, 0x0000, &midi02, nullptr },
  { 0x00, 0x00, 0x0000, &midi03, nullptr },
  { 0x00, 0x00, 0x0000, &midi04, nullptr },
  { 0x00, 0x00, 0x0000, &midi05, nullptr },
  { 0x00, 0x00, 0x0000, &midi06, nullptr },
  { 0x00, 0x00, 0x0000, &midi07, nullptr },
  { 0x00, 0x00, 0x0000, &midi08, nullptr },
  { 0x00, 0x00, 0x0000, &midi09, nullptr },
  { 0x00, 0x00, 0x0000, &midi10, nullptr },
  { 0x00, 0x00, 0x0000, &midi11, nullptr },
  { 0x00, 0x00, 0x0000, &midi12, nullptr },
  // { 0x00, 0x00, 0x0000, &midi13, nullptr },
  // { 0x00, 0x00, 0x0000, &midi14, nullptr },
  // { 0x00, 0x00, 0x0000, &midi15, nullptr },
  // { 0x00, 0x00, 0x0000, &midi16, nullptr }
};

//uint64_t usb_midi_connected[NUM_USB_MIDI_DEVICES] = { 0,0,0,0,0,0,0,0 };

void dump_usb_diagnostics() {
  uint32_t devices, pipes, transfers, strings;
  USBHost::countFree(devices, pipes, transfers, strings);
  if (devices == UINT32_MAX || pipes == UINT32_MAX || transfers == UINT32_MAX || strings == UINT32_MAX) {
    Serial_printf("USB host: %s; free pools CORRUPT (counts unavailable)\n",
                  USBHost::hadSystemError() ? "HALTED" : "no system error");
  } else {
    Serial_printf("USB host: %s; free pools devices=%lu pipes=%lu transfers=%lu strings=%lu\n",
                  USBHost::hadSystemError() ? "HALTED" : "no system error",
                  (unsigned long)devices, (unsigned long)pipes,
                  (unsigned long)transfers, (unsigned long)strings);
  }
  const auto controller = USBHost::getControllerDiagnosticInfo();
  Serial_printf("USB controller command=%08lX status=%08lX intr=%08lX frame=%lu async_hw=%08lX async_sw=%08lX port=%08lX enumeration_busy=%u\n",
                (unsigned long)controller.command, (unsigned long)controller.status,
                (unsigned long)controller.interrupt_enable, (unsigned long)controller.frame_index,
                (unsigned long)controller.async_address, (unsigned long)controller.async_software_head,
                (unsigned long)controller.port_status, (unsigned int)controller.enumerating);
  Serial_printf("USB schedules run=%u halted=%u async_enable=%u async_running=%u periodic_enable=%u periodic_running=%u\n",
                (unsigned int)((controller.command >> 0) & 1), (unsigned int)((controller.status >> 12) & 1),
                (unsigned int)((controller.command >> 5) & 1), (unsigned int)((controller.status >> 15) & 1),
                (unsigned int)((controller.command >> 4) & 1), (unsigned int)((controller.status >> 14) & 1));
  constexpr uint32_t pipe_capacity = 32;
  USBHost::PipeDiagnosticInfo pipe_info[pipe_capacity];
  const uint32_t pipe_count = USBHost::getAsyncPipeDiagnostics(pipe_info, pipe_capacity);
  Serial_printf("USB async pipes=%lu limit=%lu\n", (unsigned long)pipe_count, (unsigned long)pipe_capacity);
  for (uint32_t index = 0; index < pipe_count; ++index) {
    const auto &pipe = pipe_info[index];
    Serial_printf("USB async pipe=%08lX link=%08lX head=%u id=%04X:%04X address=%u hub=%u port=%u speed=%u type=%u direction=%u ep=%u cap=%08lX:%08lX current=%08lX next=%08lX token=%08lX dummy=%08lX\n",
                  (unsigned long)pipe.address, (unsigned long)pipe.horizontal_link,
                  (unsigned int)((pipe.capabilities1 >> 15) & 1), pipe.vid, pipe.pid,
                  (unsigned int)pipe.device_address, (unsigned int)pipe.hub, (unsigned int)pipe.port,
                  (unsigned int)pipe.speed, (unsigned int)pipe.type, (unsigned int)pipe.direction,
                  (unsigned int)((pipe.capabilities1 >> 8) & 15),
                  (unsigned long)pipe.capabilities1, (unsigned long)pipe.capabilities2,
                  (unsigned long)pipe.current, (unsigned long)pipe.next,
                  (unsigned long)pipe.token, (unsigned long)pipe.dummy);
      Serial_printf("USB async work pipe=%08lX submitted=%lu completed=%lu errors=%lu pending=%lu active=%lu first=%08lX first_token=%08lX first_next=%08lX next_pending=%u truncated=%u\n",
              (unsigned long)pipe.address, (unsigned long)pipe.transfer_submissions,
              (unsigned long)pipe.transfer_completions, (unsigned long)pipe.transfer_errors,
              (unsigned long)pipe.pending_count, (unsigned long)pipe.active_count,
              (unsigned long)pipe.first_pending, (unsigned long)pipe.first_pending_token,
              (unsigned long)pipe.first_pending_next, (unsigned int)pipe.next_is_pending,
              (unsigned int)pipe.followup_truncated);
  }
  const auto info = USBHost::getDiagnosticInfo();
  Serial_printf("USB error records=%lu last=%s (%s) at=%lu ms state=%u detail=%08lX\n",
                (unsigned long)info.count, USBHost::diagnosticErrorName(info.error),
                info.previous_boot ? "previous boot" : "this boot",
                (unsigned long)info.at_ms, info.state, (unsigned long)info.detail);
  if (info.count > 0) {
    Serial_printf("USB error device=%04X:%04X address=%u hub=%u port=%u\n",
                  info.vid, info.pid, info.address, info.hub, info.port);
  } else {
    Serial_println("USB error device unavailable: no retained error event");
  }
  const auto progress = USBHost::getPreviousDiagnosticProgress();
  Serial_printf("USB previous boot phase=%s at=%lu ms\n",
                USBHost::diagnosticPhaseName(progress.phase), (unsigned long)progress.at_ms);
  USBHub *hubs[] = { &hub1, &hub2, &hub3, &hub4 };
  for (unsigned int hub_index = 0; hub_index < sizeof(hubs) / sizeof(hubs[0]); ++hub_index) {
    USBHub *hub = hubs[hub_index];
    const auto hub_info = hub->getPortDiagnostics();
    const uint16_t vid = hub->idVendor();
    if (!vid && !hub_info.port_count && !hub_info.change_pipe_present) continue;
    Serial_printf("USB hub slot=%u id=%04X:%04X ports=%u change_pipe=%u change_bits=%08lX reset_port=%u\n",
                  hub_index, vid, hub->idProduct(), (unsigned int)hub_info.port_count,
                  (unsigned int)hub_info.change_pipe_present, (unsigned long)hub_info.change_bits,
                  (unsigned int)hub_info.reset_port);
    for (uint8_t port_index = 0; port_index < hub_info.port_count; ++port_index) {
      const auto &port = hub_info.ports[port_index];
      Serial_printf("USB hub port=%u:%u status=%08lX state=%u child=%u id=%04X:%04X address=%u enum=%u\n",
                    hub_index, (unsigned int)(port_index + 1), (unsigned long)port.status,
                    (unsigned int)port.state, (unsigned int)port.has_device, port.vid, port.pid,
                    (unsigned int)port.address, (unsigned int)port.enumeration_state);
    }
  }
  for (unsigned int port = 0; port < NUM_USB_MIDI_DEVICES; ++port) {
    auto *device = usb_midi_slots[port].device;
    if (device == nullptr) continue;
    const auto tx = device->getTransmitDiagnosticInfo();
    Serial_printf("USB MIDI port=%u id=%04X:%04X ready=%u pending=%u realtime=%u dropped=%lu realtime_dropped=%lu\n",
                  port, device->idVendor(), device->idProduct(),
                  (unsigned int)device->hasTransmitQueueStorage(),
                  (unsigned int)device->getTransmitPendingCount(),
                  (unsigned int)device->getRealtimeTransmitPendingCount(),
                  (unsigned long)device->getTransmitDropCount(),
                  (unsigned long)device->getRealtimeTransmitDropCount());
    Serial_printf("USB MIDI tx port=%u buffers=%u/%u capacity=%u timer=%lu submitted=%lu completed=%lu errors=%lu\n",
                  port, (unsigned int)tx.buffer1_count, (unsigned int)tx.buffer2_count,
                  (unsigned int)tx.packet_capacity, (unsigned long)tx.timer_callbacks,
                  (unsigned long)tx.submissions, (unsigned long)tx.completions,
                  (unsigned long)tx.errors);
  }
}

static void disconnect_usb_midi_slot(uint8_t idx) {
  DeviceBehaviourUSBBase *behaviour = usb_midi_slots[idx].behaviour;
  usb_midi_slots[idx].behaviour = nullptr;
  if (behaviour != nullptr && behaviour->device == usb_midi_slots[idx].device) {
    Serial_printf(F("Disconnecting usb_midi_slot %i behaviour\n"), idx);
    behaviour->disconnect_device();
  }
}

// assign device to port and set appropriate handlers
void setup_usb_midi_device(uint8_t idx, uint32_t packed_id = 0x00000000) {
  uint16_t vid, pid;
  if (packed_id==0) {
    vid = usb_midi_slots[idx].device->idVendor();
    pid = usb_midi_slots[idx].device->idProduct();
    packed_id = (usb_midi_slots[idx].device->idVendor()<<16) | (usb_midi_slots[idx].device->idProduct());
  } else {
    vid = packed_id >> 16;
    pid = 0x0000FFFF & packed_id;
  }
  if ((uint32_t)((usb_midi_slots[idx].device->idVendor()<<16) | (usb_midi_slots[idx].device->idProduct())) != packed_id) {
      Serial_printf(F("packed_id %08X and newly-generated packed_id %08X don't match already?!"), 
        (usb_midi_slots[idx].device->idVendor()<<16) | (usb_midi_slots[idx].device->idProduct()),
        packed_id 
      );
      return;
  }
  Serial_printf(F("USB Port %d changed from %08X to %08X (now "), idx, usb_midi_slots[idx].packed_id, packed_id);
  if (usb_midi_slots[idx].device!=nullptr)
    Serial_printf("'%s' '%s')\n", usb_midi_slots[idx].device->manufacturer(), usb_midi_slots[idx].device->product());
  else
    Serial_println(F("disconnected)"));
  usb_midi_slots[idx].packed_id = packed_id;

  // remove handlers that might already be set on this port -- new ones assigned below thru xxx_init() functions
  disconnect_usb_midi_slot(idx);

  if (packed_id==0) {
    usb_midi_slots[idx].packed_id = 0;
    Serial_printf(F("Disconnected device on port %i\n"), idx);
    return;
  }

  // attempt to connect this device to a registered behaviour type
  if (behaviour_manager->attempt_usb_device_connect(idx, packed_id))
    return;

  //usb_midi_connected[idx] = packed_id;
  usb_midi_slots[idx].packed_id = packed_id;

  Serial_printf(F("Detected unknown (or disabled) USBMIDI device vid=%04x pid=%04x\n"), vid, pid);
}


void update_usb_midi_device_connections() {
  uint32_t packed_ids[NUM_USB_MIDI_DEVICES];
  // only the ID snapshot is done with IRQs off; connect/disconnect work needs the USB ISR running
  #ifdef IRQ_PROTECT_USB_CHANGES
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
  #endif
  {
    for (int port = 0 ; port < NUM_USB_MIDI_DEVICES ; port++) {
      packed_ids[port] = (usb_midi_slots[port].device->idVendor()<<16) | (usb_midi_slots[port].device->idProduct());
    }
  }
  for (int port = 0 ; port < NUM_USB_MIDI_DEVICES ; port++) {
    if (usb_midi_slots[port].packed_id != packed_ids[port]) {
      disconnect_usb_midi_slot(port);
    }
  }
  for (int port = 0 ; port < NUM_USB_MIDI_DEVICES ; port++) {
      //Serial_printf("update_usb_midi_device_connections() checking port %i/%i\n", port+1, NUM_USB_MIDI_DEVICES);
      uint32_t packed_id = packed_ids[port];
      //Serial.printf("packed %04X and %04X to %08X\n", usb_midi_slots[port].device->idVendor(),  usb_midi_slots[port].device->idProduct(), packed_id);
      if (usb_midi_slots[port].packed_id != packed_id) {
        // device at this port has changed since we last saw it -- ie, disconnection or connection
        // unassign the midi_xxx helper pointers if appropriate
        //usb_midi_slots[port].behaviour = nullptr;
        Serial_printf(F("update_usb_midi_device_connections: device at port %i is %08X which differs from current %08X!\n"), port, packed_id, usb_midi_slots[port].packed_id);
        // call setup_usb_midi_device() to assign device to port and set handlers
        setup_usb_midi_device(port, packed_id);
        Serial_println(F("-----"));
      }
  }
  //Serial_println("returning from update_usb_midi_device_connections");
}

//#define SINGLE_FRAME_READ_ONCE
#define SINGLE_FRAME_READ_ALL

/*void read_midi_usb_devices() {
  #ifdef SINGLE_FRAME_READ_ALL
    for (unsigned int i = 0 ; i < NUM_USB_MIDI_DEVICES ; i++) {
      while(usb_midi_slots[i].device!=nullptr && usb_midi_slots[i].device->read()); //device->read());
    }
  #else
    #ifdef SINGLE_FRAME_READ_ONCE
      //static int counter;
      for (unsigned int i = 0 ; i < NUM_USB_MIDI_DEVICES ; i++) {
        //while(usb_midi_device[i]->read());
        if (usb_midi_slots[i].device!=nullptr && usb_midi_slots[i].device->read()) {
          //usb_midi_device[counter%NUM_USB_MIDI_DEVICES]->sendNoteOn(random(0,127),random(0,127),random(1,16));
          //Serial.printf("%i: read data from %04x:%04x\n", counter, usb_midi_device[i]->idVendor(), usb_midi_device[i]->idProduct());
        }
        //counter++;
      }
    #else
      static int counter;
      // only all messages from one device per loop
      if (counter>=NUM_USB_MIDI_DEVICES)
        counter = 0;
      while(usb_midi_slots[counter].read());
      counter++;
    #endif
  #endif
}*/


//FLASHMEM 
void setup_multi_usb() { // error: void setup_multi_usb() causes a section type conflict with virtual void DeviceBehaviourUltimateBase::setup_callbacks()
  Serial_print(F("Arduino initialising usb/midi...")); Serial_flush();

  for (unsigned int port = 0; port < NUM_USB_MIDI_DEVICES; port++) {
    if (!usb_midi_slots[port].device->beginTransmitQueues()) {
      Serial_printf("USB MIDI port %u: transmit queue allocation failed; congestion protection unavailable\n", port);
    }
  }

  Usb.begin();
  Serial_println(F("Usb.begin() returned")); Serial_flush();
  for (unsigned int i = 0 ; i < 5 ; i++) {
    Serial_printf(F("%i/5: Waiting 500ms for USB to settle down.."), i+1); Serial_flush();
    Usb.Task();
    tft_print(".");
    delay(500);
  }
  tft_print("done.\n");
  Serial_println(F("setup_multi_usb() finishing.")); Serial_flush();
}

#endif