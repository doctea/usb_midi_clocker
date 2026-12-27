// Desktop sim: global hardware objects that the shims declare.
#ifdef DESKTOP_SIM

#include <SPI.h>
#include <Wire.h>

#include "desktop_midi.h"

SPIClass SPI;
usb_midi_class usbMIDI;
TwoWire Wire, Wire1, Wire2;

#endif
