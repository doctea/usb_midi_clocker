#include "behaviours/behaviour_apckey25.h"

DeviceBehaviour_APCKey25 *behaviour_apckey25 = nullptr;

void apckey25_handle_control_change(uint8_t inChannel, uint8_t inNumber, uint8_t inValue) {
    //Serial.printf("keystep_handle_control_change(%i, %i, %i)...\n", inChannel, inNumber, inValue); Serial_flush();
    if (behaviour_apckey25!=nullptr) behaviour_apckey25->receive_control_change(inChannel, inNumber, inValue);
    //Serial.printf("...did keystep_handle_control_change(%i, %i, %i)!\n", inChannel, inNumber, inValue); Serial_flush();
}

void apckey25_handle_note_on(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity) {
    if (behaviour_apckey25!=nullptr) behaviour_apckey25->receive_note_on(inChannel, inNumber, inVelocity);
}

void apckey25_handle_note_off(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity) {
    if (behaviour_apckey25!=nullptr) behaviour_apckey25->receive_note_off(inChannel, inNumber, inVelocity);
}

void apckey25_handle_pitchbend(uint8_t inChannel, int bend) {
    if (behaviour_apckey25!=nullptr) behaviour_apckey25->receive_pitch_bend(inChannel, bend);
}
