// Desktop sim: just enough of USBHost_t36 for code that names its types.
// There is no USB host on the desktop (ENABLE_USB is off), so nothing ever connects.
// MIDIDeviceBase is the seam for Stage 2: a PC MIDI port can stand in for a USB device.
#pragma once

#include <Arduino.h>

#include "desktop_midi.h"

class USBHost {
	public:
	void begin() {}
	void Task() {}
};

class USBDriver {
	public:
	virtual ~USBDriver() {}
	uint16_t idVendor() { return 0; }
	uint16_t idProduct() { return 0; }
	const uint8_t *manufacturer() { return (const uint8_t*)""; }
	const uint8_t *product() { return (const uint8_t*)""; }
	const uint8_t *serialNumber() { return (const uint8_t*)""; }
	operator bool() { return false; }
};

class MIDIDeviceBase : public DesktopMIDIPort, public USBDriver {
	public:
	using DesktopMIDIPort::read;
	using DesktopMIDIPort::send;
};

class MIDIDevice : public MIDIDeviceBase {
	public:
	MIDIDevice(USBHost &) {}
};
typedef MIDIDevice MIDIDevice_BigBuffer;
typedef MIDIDevice MIDIDevice_BiggerBuffer;

class USBHub {
	public:
	USBHub(USBHost &) {}
};
