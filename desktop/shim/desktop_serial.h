// Desktop sim: serial ports.
//
// Serial  = the USB serial port on the Teensy.  Here it listens on a TCP port, so the
//           remote viewer can connect with  python viewer.py socket://localhost:PORT
//           Everything written is also echoed to stdout, minus the binary frame data.
// Serial1..Serial8 = the DIN MIDI UARTs.  Output is thrown away, input is always empty.
#pragma once

#include "Stream.h"

class DesktopSerial : public Stream {
	public:
	void begin(unsigned long) {}
	void end() {}
	// "Is a host listening?"  Always true, so logs still reach stdout with no viewer.
	explicit operator bool() { return true; }
	bool dtr() { return true; }

	int available() override;
	int read() override;
	int peek() override;
	size_t write(uint8_t byte) override;
	size_t write(const uint8_t *buffer, size_t size) override;
	using Print::write;
	int availableForWrite() override { return 1 << 20; }
	void flush() override;

	int getReadError() { return 0; }
	void clearReadError() {}
	void clear() {}
};
extern DesktopSerial Serial;

class HardwareSerial : public Stream {
	public:
	void begin(unsigned long, uint16_t = 0) {}
	void end() {}
	explicit operator bool() { return true; }
	int available() override { return 0; }
	int read() override { return -1; }
	int peek() override { return -1; }
	size_t write(uint8_t) override { return 1; }
	size_t write(const uint8_t *, size_t size) override { return size; }
	using Print::write;
	void addMemoryForRead(void *, size_t) {}
	void addMemoryForWrite(void *, size_t) {}
	void setRX(uint8_t) {}
	void setTX(uint8_t) {}
	void clear() {}
};
extern HardwareSerial Serial1, Serial2, Serial3, Serial4, Serial5, Serial6, Serial7, Serial8;

// desktop/src/desktop_serial.cpp: called once per main-loop pass to accept/read the socket
bool desktop_serial_begin(uint16_t port);	// false if the port can't be opened
void desktop_serial_poll();
