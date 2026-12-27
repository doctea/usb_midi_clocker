// Desktop sim: stands in for the Teensy core's Arduino.h.
// Only what the clocker and its libraries use.  Hardware calls are no-ops.
#pragma once

#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <type_traits>

#include "Print.h"
#include "Stream.h"
#include "WString.h"

typedef uint8_t byte;
typedef bool boolean;
typedef uint16_t word;
typedef unsigned int uint;	// newlib (the Teensy's C library) provides this; Windows doesn't

// memory placement attributes: meaningless on the desktop
#define FLASHMEM
#define EXTMEM
#define DMAMEM
#define PROGMEM
#define FASTRUN
#define F(text) (text)
#define PSTR(text) (text)
#define pgm_read_byte(address) (*(const uint8_t*)(address))
#define pgm_read_word(address) (*(const uint16_t*)(address))
#define pgm_read_dword(address) (*(const uint32_t*)(address))
#define pgm_read_ptr(address) (*(void * const *)(address))
#define strlen_P strlen
#define strcpy_P strcpy
#define sprintf_P sprintf
#define snprintf_P snprintf
class __FlashStringHelper;

// pins
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define INPUT_PULLDOWN 3
#define LED_BUILTIN 13
#define BUILTIN_SDCARD 254
#define SDA 18
#define SCL 19
#define MOSI 11
#define MISO 12
#define SCK 13
#define CHANGE 4
#define FALLING 2
#define RISING 3

inline void pinMode(uint8_t, uint8_t) {}
inline void digitalWrite(uint8_t, uint8_t) {}
inline void digitalWriteFast(uint8_t, uint8_t) {}
inline int digitalRead(uint8_t) { return HIGH; }
inline int digitalReadFast(uint8_t) { return HIGH; }
inline int analogRead(uint8_t) { return 0; }
inline void analogWrite(uint8_t, int) {}
inline void analogReadResolution(unsigned int) {}
inline void analogWriteResolution(unsigned int) {}
inline void attachInterrupt(uint8_t, void (*)(void), int) {}
inline void detachInterrupt(uint8_t) {}
inline int digitalPinToInterrupt(int pin) { return pin; }

// time: implemented in desktop/src/arduino_core.cpp
uint32_t millis();
uint32_t micros();
void delay(uint32_t milliseconds);
void delayMicroseconds(uint32_t microseconds);
void yield();

// single-threaded, so interrupts are a no-op
inline void noInterrupts() {}
inline void interrupts() {}
#define __disable_irq() do {} while (0)
#define __enable_irq() do {} while (0)

// Teensy external RAM: plain heap on the desktop
inline void *extmem_malloc(size_t size) { return malloc(size); }
inline void *extmem_calloc(size_t count, size_t size) { return calloc(count, size); }
inline void *extmem_realloc(void *pointer, size_t size) { return realloc(pointer, size); }
inline void extmem_free(void *pointer) { free(pointer); }

// Arduino maths helpers.  Templates rather than macros, so <algorithm> still works.
#ifndef PI
	#define PI 3.1415926535897932384626433832795
#endif
#define HALF_PI 1.5707963267948966192313216916398
#define TWO_PI 6.283185307179586476925286766559
#define DEG_TO_RAD 0.017453292519943295769236907684886
#define RAD_TO_DEG 57.295779513082320876798154814105

template <class A, class B>
inline auto min(A a, B b) -> typename std::common_type<A, B>::type {
	if (b < a)
		return b;
	return a;
}
template <class A, class B>
inline auto max(A a, B b) -> typename std::common_type<A, B>::type {
	if (a < b)
		return b;
	return a;
}
template <class T, class L, class H>
inline T constrain(T value, L low, H high) {
	if (value < (T)low)
		return (T)low;
	if (value > (T)high)
		return (T)high;
	return value;
}
inline long map(long x, long in_min, long in_max, long out_min, long out_max) {
	if (in_max == in_min)
		return out_min;
	return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}
template <class T>
inline T sq(T x) { return x * x; }
#define radians(deg) ((deg) * DEG_TO_RAD)
#define degrees(rad) ((rad) * RAD_TO_DEG)
#define bitRead(value, bit) (((value) >> (bit)) & 0x01)
#define bitSet(value, bit) ((value) |= (1UL << (bit)))
#define bitClear(value, bit) ((value) &= ~(1UL << (bit)))
#define bitWrite(value, bit, bitvalue) ((bitvalue) ? bitSet(value, bit) : bitClear(value, bit))
#define bit(b) (1UL << (b))
#define lowByte(w) ((uint8_t)((w) & 0xff))
#define highByte(w) ((uint8_t)((w) >> 8))

long random(long howbig);
long random(long howsmall, long howbig);
void randomSeed(unsigned long seed);

// elapsedMillis / elapsedMicros, as in the Teensy core
class elapsedMillis {
	public:
	elapsedMillis() { started = millis(); }
	elapsedMillis(unsigned long value) { started = millis() - value; }
	operator unsigned long() const { return millis() - started; }
	elapsedMillis &operator=(unsigned long value) { started = millis() - value; return *this; }
	private:
	unsigned long started;
};
class elapsedMicros {
	public:
	elapsedMicros() { started = micros(); }
	elapsedMicros(unsigned long value) { started = micros() - value; }
	operator unsigned long() const { return micros() - started; }
	elapsedMicros &operator=(unsigned long value) { started = micros() - value; return *this; }
	private:
	unsigned long started;
};

// Teensy reset-reason register: nothing to report
#define SRC_SRSR 0UL

// CrashReport: never anything to report on the desktop
class DesktopCrashReport : public Printable {
	public:
	explicit operator bool() { return false; }
	size_t printTo(Print &) const override { return 0; }
	void clear() {}
};
extern DesktopCrashReport CrashReport;

// IntervalTimer: hardware timer callbacks.  Not driven on the desktop (see desktop/README.md).
class IntervalTimer {
	public:
	template <typename Period>
	bool begin(void (*callback)(), Period) { this->callback = callback; return true; }
	void end() { callback = nullptr; }
	void priority(uint8_t) {}
	template <typename Period>
	void update(Period) {}
	private:
	void (*callback)() = nullptr;
};

// The serial ports: Serial is a TCP socket (the remote viewer connects to it)
// and is echoed to stdout; Serial1..8 (DIN MIDI) go nowhere.
#include "desktop_serial.h"

// usbMIDI: the Teensy's USB MIDI link to the computer
#include "desktop_midi.h"

// Teensy RTC
class DesktopTeensy3Clock {
	public:
	time_t get() { return time(nullptr); }
	void set(time_t) {}
};
extern DesktopTeensy3Clock Teensy3Clock;

#include "util/atomic.h"

// entry points, as in the Arduino core
void setup();
void loop();

// Teensy bootloader entry: nothing to reboot into on the desktop
inline void _reboot_Teensyduino_() { exit(0); }
