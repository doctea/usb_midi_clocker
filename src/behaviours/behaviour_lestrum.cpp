#include <Arduino.h>

#include "Config.h"
#include "ConfigMidi.h"
#include "behaviours/behaviour_base_serial.h"

#include "behaviours/behaviour_lestrum.h"

DeviceBehaviour_LeStrum *behaviour_lestrum = new DeviceBehaviour_LeStrum(); //(&ENABLE_LESTRUM, (midi::MidiInterface<midi::SerialMIDI<HardwareSerial>>*)nullptr);

// callback
void lestrum_note_on(byte channel, byte note, byte velocity) {
    if (behaviour_lestrum->debug) Serial_printf(F("lestrum_note_on (%i,\t%i,\t%i)\n"), channel, note, velocity);
    behaviour_lestrum->receive_note_on(channel, note, velocity);
}
// callback
void lestrum_note_off(byte channel, byte note, byte velocity) {
    if (behaviour_lestrum->debug) Serial_printf(F("lestrum_note_off(%i,\t%i,\t%i)\n"), channel, note, velocity);
    behaviour_lestrum->receive_note_off(channel, note, velocity);
}