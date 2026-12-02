// Desktop sim: Arduino Print, the base of Serial, File and SerialOutput.
#pragma once

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "WString.h"

#define DEC 10
#define HEX 16
#define OCT 8
#define BIN 2

class Print;

// Arduino's Printable: anything that knows how to print itself.
class Printable {
	public:
	virtual ~Printable() {}
	virtual size_t printTo(Print &target) const = 0;
};

class Print {
	public:
	virtual ~Print() {}

	virtual size_t write(uint8_t byte) = 0;
	virtual size_t write(const uint8_t *buffer, size_t size) {
		size_t count = 0;
		while (size--)
			count += write(*buffer++);
		return count;
	}
	size_t write(const char *text) {
		if (!text)
			return 0;
		return write((const uint8_t*)text, strlen(text));
	}
	size_t write(const char *buffer, size_t size) { return write((const uint8_t*)buffer, size); }
	virtual int availableForWrite() { return 1 << 20; }
	virtual void flush() {}

	int getWriteError() { return write_error; }
	void clearWriteError() { write_error = 0; }

	size_t print(const char *text) { return write(text); }
	size_t print(char *text) { return write((const char*)text); }
	size_t print(const String &text) { return write((const uint8_t*)text.c_str(), text.length()); }
	size_t print(char c) { return write((uint8_t)c); }
	size_t print(unsigned char value, int base = DEC) { return print((unsigned long)value, base); }
	size_t print(int value, int base = DEC) { return print((long)value, base); }
	size_t print(unsigned int value, int base = DEC) { return print((unsigned long)value, base); }
	size_t print(long value, int base = DEC) {
		if (base == DEC)
			return printf("%ld", value);
		return print((unsigned long)value, base);
	}
	size_t print(unsigned long value, int base = DEC) { return print(String(value, (unsigned char)base)); }
	size_t print(long long value, int base = DEC) {
		if (base == DEC)
			return printf("%lld", value);
		return print(String((unsigned long)value, (unsigned char)base));
	}
	size_t print(unsigned long long value, int base = DEC) {
		if (base == DEC)
			return printf("%llu", value);
		return print(String((unsigned long)value, (unsigned char)base));
	}
	size_t print(double value, int digits = 2) { return printf("%.*f", digits, value); }
	size_t print(const Printable &item) { return item.printTo(*this); }

	size_t println() { return write("\r\n"); }
	template <typename T>
	size_t println(const T &value) { size_t count = print(value); return count + println(); }
	template <typename T>
	size_t println(const T &value, int format) { size_t count = print(value, format); return count + println(); }

	size_t printf(const char *format, ...) __attribute__((format(printf, 2, 3))) {
		va_list args;
		va_start(args, format);
		size_t count = vprintf_to_self(format, args);
		va_end(args);
		return count;
	}

	protected:
	void setWriteError(int error = 1) { write_error = error; }

	size_t vprintf_to_self(const char *format, va_list args) {
		char buffer[512];
		va_list copy;
		va_copy(copy, args);
		int needed = vsnprintf(buffer, sizeof(buffer), format, args);
		if (needed < 0) {
			va_end(copy);
			return 0;
		}
		if ((size_t)needed < sizeof(buffer)) {
			va_end(copy);
			return write((const uint8_t*)buffer, (size_t)needed);
		}
		char *large = new char[needed + 1];
		vsnprintf(large, needed + 1, format, copy);
		va_end(copy);
		size_t count = write((const uint8_t*)large, (size_t)needed);
		delete[] large;
		return count;
	}

	private:
	int write_error = 0;
};
