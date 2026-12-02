// Desktop sim: time, random numbers and the global objects the Teensy core provides.
#ifdef DESKTOP_SIM

#include <Arduino.h>

#include <chrono>
#include <random>
#include <thread>

static const auto program_start = std::chrono::steady_clock::now();

uint32_t micros() {
	auto elapsed = std::chrono::steady_clock::now() - program_start;
	return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count();
}

uint32_t millis() {
	auto elapsed = std::chrono::steady_clock::now() - program_start;
	return (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
}

void yield() {
	desktop_serial_poll();
}

void delay(uint32_t milliseconds) {
	const uint32_t started = millis();
	while (millis() - started < milliseconds) {
		desktop_serial_poll();
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
}

void delayMicroseconds(uint32_t microseconds) {
	const uint32_t started = micros();
	while (micros() - started < microseconds) {
		// busy-wait: these are short
	}
}

static std::mt19937 random_engine(12345);

void randomSeed(unsigned long seed) {
	random_engine.seed((uint32_t)seed);
}

long random(long howbig) {
	if (howbig <= 0)
		return 0;
	return (long)(random_engine() % (uint32_t)howbig);
}

long random(long howsmall, long howbig) {
	if (howsmall >= howbig)
		return howsmall;
	return howsmall + random(howbig - howsmall);
}

DesktopCrashReport CrashReport;
DesktopTeensy3Clock Teensy3Clock;
HardwareSerial Serial1, Serial2, Serial3, Serial4, Serial5, Serial6, Serial7, Serial8;

#endif
