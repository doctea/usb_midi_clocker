// Desktop sim: Arduino Stream (Print plus reading).
#pragma once

#include "Print.h"

class Stream : public Print {
	public:
	virtual int available() = 0;
	virtual int read() = 0;
	virtual int peek() = 0;

	void setTimeout(unsigned long milliseconds) { timeout_ms = milliseconds; }
	unsigned long getTimeout() { return timeout_ms; }

	// No blocking waits on the desktop: these read whatever is already there.
	size_t readBytes(char *buffer, size_t length) {
		size_t count = 0;
		while (count < length && available() > 0) {
			int c = read();
			if (c < 0)
				break;
			buffer[count++] = (char)c;
		}
		return count;
	}
	size_t readBytes(uint8_t *buffer, size_t length) { return readBytes((char*)buffer, length); }
	size_t readBytesUntil(char terminator, char *buffer, size_t length) {
		size_t count = 0;
		while (count < length && available() > 0) {
			int c = read();
			if (c < 0 || c == terminator)
				break;
			buffer[count++] = (char)c;
		}
		return count;
	}
	size_t readBytesUntil(char terminator, uint8_t *buffer, size_t length) {
		return readBytesUntil(terminator, (char*)buffer, length);
	}
	String readStringUntil(char terminator) {
		String result;
		while (available() > 0) {
			int c = read();
			if (c < 0 || c == terminator)
				break;
			result += (char)c;
		}
		return result;
	}
	String readString() {
		String result;
		while (available() > 0) {
			int c = read();
			if (c < 0)
				break;
			result += (char)c;
		}
		return result;
	}
	long parseInt() {
		String digits;
		while (available() > 0) {
			int c = peek();
			if ((c >= '0' && c <= '9') || (c == '-' && digits.length() == 0)) {
				digits += (char)read();
			} else if (digits.length() == 0) {
				read();
			} else {
				break;
			}
		}
		return digits.toInt();
	}

	protected:
	unsigned long timeout_ms = 1000;
};
