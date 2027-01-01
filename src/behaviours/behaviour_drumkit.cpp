#include <Arduino.h>

#include "Config.h"
#include "ConfigMidi.h"
#include "behaviours/behaviour_base_serial.h"

#include "behaviours/behaviour_drumkit.h"

#include "midi_helpers.h"

DeviceBehaviour_DrumKit *behaviour_drumkit = new DeviceBehaviour_DrumKit(); //(&ENABLE_LESTRUM, (midi::MidiInterface<midi::SerialMIDI<HardwareSerial>>*)nullptr);

// callback
void drumkit_note_on(byte channel, byte pitch, byte velocity) {
    Serial_printf(F("drumkit_note_on(%d, %s (%d), %d)"), channel, get_note_name_c(pitch, channel), pitch, velocity);
    behaviour_drumkit->receive_note_on(channel, pitch, velocity);
}
// callback for note off
void drumkit_note_off(byte channel, byte pitch, byte velocity) {
    Serial_printf(F("drumkit_note_off(%d, %s (%d), %d)"), channel, get_note_name_c(pitch, channel), pitch, velocity);
    behaviour_drumkit->receive_note_off(channel, pitch, velocity);
}