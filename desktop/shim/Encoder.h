// Desktop sim: the panel encoder never turns.  Input comes from the remote viewer instead.
#pragma once

#include <Arduino.h>

class Encoder {
	public:
	Encoder(uint8_t, uint8_t) {}
	int32_t read() { return position; }
	void write(int32_t value) { position = value; }
	int32_t readAndReset() {
		int32_t value = position;
		position = 0;
		return value;
	}
	private:
	int32_t position = 0;
};
