// Desktop sim: no SPI bus.
#pragma once

#include <Arduino.h>

#define SPI_MODE0 0
#define MSBFIRST 1

class SPISettings {
	public:
	SPISettings() {}
	SPISettings(uint32_t, uint8_t, uint8_t) {}
};

class SPIClass {
	public:
	void begin() {}
	void end() {}
	void beginTransaction(SPISettings) {}
	void endTransaction() {}
	uint8_t transfer(uint8_t) { return 0; }
	void setMOSI(uint8_t) {}
	void setMISO(uint8_t) {}
	void setSCK(uint8_t) {}
};
extern SPIClass SPI;
