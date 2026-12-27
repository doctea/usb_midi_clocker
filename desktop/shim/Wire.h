// Desktop sim: an I2C bus with nothing on it.  Every device probe fails, as if unplugged.
#pragma once

#include <Arduino.h>

class TwoWire : public Stream {
	public:
	void begin() {}
	void end() {}
	void setClock(uint32_t) {}
	void setSDA(uint8_t) {}
	void setSCL(uint8_t) {}
	void beginTransmission(uint8_t) {}
	// 2 = "address not acknowledged", the same as an empty bus
	uint8_t endTransmission(bool = true) { return 2; }
	uint8_t requestFrom(uint8_t, uint8_t, bool = true) { return 0; }
	int available() override { return 0; }
	int read() override { return -1; }
	int peek() override { return -1; }
	size_t write(uint8_t) override { return 1; }
	size_t write(const uint8_t *, size_t size) override { return size; }
	using Print::write;
};
extern TwoWire Wire, Wire1, Wire2;
