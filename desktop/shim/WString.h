// Desktop sim: a cut-down Arduino String, backed by std::string.
#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

class String {
	public:
	String() {}
	String(const char *text) : data(text ? text : "") {}
	String(const std::string &text) : data(text) {}
	String(char c) : data(1, c) {}
	String(int value, unsigned char base = 10) { set_integer((long)value, base); }
	String(unsigned int value, unsigned char base = 10) { set_unsigned((unsigned long)value, base); }
	String(long value, unsigned char base = 10) { set_integer(value, base); }
	String(unsigned long value, unsigned char base = 10) { set_unsigned(value, base); }
	String(long long value) { data = std::to_string(value); }
	String(unsigned long long value) { data = std::to_string(value); }
	String(float value, unsigned char decimals = 2) { set_float(value, decimals); }
	String(double value, unsigned char decimals = 2) { set_float(value, decimals); }

	const char *c_str() const { return data.c_str(); }
	unsigned int length() const { return (unsigned int)data.length(); }
	bool reserve(unsigned int size) { data.reserve(size); return true; }

	char charAt(unsigned int index) const {
		if (index < data.length())
			return data[index];
		return 0;
	}
	char operator[](unsigned int index) const { return charAt(index); }
	char &operator[](unsigned int index) { return data[index]; }

	String &operator=(const char *text) { data = text ? text : ""; return *this; }
	String &operator+=(const String &other) { data += other.data; return *this; }
	String &operator+=(const char *text) { if (text) data += text; return *this; }
	String &operator+=(char c) { data += c; return *this; }
	String &operator+=(int value) { data += String(value).data; return *this; }
	String &operator+=(unsigned int value) { data += String(value).data; return *this; }
	String &operator+=(long value) { data += String(value).data; return *this; }
	String &operator+=(unsigned long value) { data += String(value).data; return *this; }
	String &operator+=(float value) { data += String(value).data; return *this; }
	String &operator+=(double value) { data += String(value).data; return *this; }

	bool concat(const String &other) { data += other.data; return true; }
	bool concat(const char *text) { if (text) data += text; return true; }
	bool concat(char c) { data += c; return true; }

	bool operator==(const String &other) const { return data == other.data; }
	bool operator==(const char *text) const { return text && data == text; }
	bool operator!=(const String &other) const { return data != other.data; }
	bool operator!=(const char *text) const { return !(*this == text); }
	bool operator<(const String &other) const { return data < other.data; }
	bool equals(const String &other) const { return data == other.data; }
	bool equals(const char *text) const { return *this == text; }
	bool equalsIgnoreCase(const String &other) const {
		if (data.length() != other.data.length())
			return false;
		for (size_t i = 0; i < data.length(); i++) {
			if (tolower((unsigned char)data[i]) != tolower((unsigned char)other.data[i]))
				return false;
		}
		return true;
	}
	bool startsWith(const String &prefix) const { return data.rfind(prefix.data, 0) == 0; }
	bool endsWith(const String &suffix) const {
		if (suffix.data.length() > data.length())
			return false;
		return data.compare(data.length() - suffix.data.length(), suffix.data.length(), suffix.data) == 0;
	}

	int indexOf(char c, unsigned int from = 0) const { return to_index(data.find(c, from)); }
	int indexOf(const String &text, unsigned int from = 0) const { return to_index(data.find(text.data, from)); }
	int lastIndexOf(char c) const { return to_index(data.rfind(c)); }
	int lastIndexOf(const String &text) const { return to_index(data.rfind(text.data)); }

	String substring(unsigned int from) const {
		if (from >= data.length())
			return String();
		return String(data.substr(from));
	}
	String substring(unsigned int from, unsigned int to) const {
		if (from > to) {
			unsigned int swap = from;
			from = to;
			to = swap;
		}
		if (from >= data.length())
			return String();
		return String(data.substr(from, to - from));
	}

	void replace(const String &find, const String &replacement) {
		if (find.data.empty())
			return;
		size_t position = 0;
		while ((position = data.find(find.data, position)) != std::string::npos) {
			data.replace(position, find.data.length(), replacement.data);
			position += replacement.data.length();
		}
	}
	void replace(char find, char replacement) {
		for (char &c : data) {
			if (c == find)
				c = replacement;
		}
	}
	// Teensy's String::remove() returns the string, so calls can be chained
	String &remove(unsigned int index) {
		if (index < data.length())
			data.erase(index);
		return *this;
	}
	String &remove(unsigned int index, unsigned int count) {
		if (index < data.length())
			data.erase(index, count);
		return *this;
	}
	void toLowerCase() { for (char &c : data) c = (char)tolower((unsigned char)c); }
	void toUpperCase() { for (char &c : data) c = (char)toupper((unsigned char)c); }
	void trim() {
		const char *whitespace = " \t\r\n";
		size_t start = data.find_first_not_of(whitespace);
		if (start == std::string::npos) {
			data.clear();
			return;
		}
		size_t end = data.find_last_not_of(whitespace);
		data = data.substr(start, end - start + 1);
	}

	long toInt() const { return strtol(data.c_str(), nullptr, 10); }
	float toFloat() const { return strtof(data.c_str(), nullptr); }
	double toDouble() const { return strtod(data.c_str(), nullptr); }

	void toCharArray(char *buffer, unsigned int size, unsigned int index = 0) const {
		getBytes((unsigned char*)buffer, size, index);
	}
	void getBytes(unsigned char *buffer, unsigned int size, unsigned int index = 0) const {
		if (!buffer || size == 0)
			return;
		if (index >= data.length()) {
			buffer[0] = 0;
			return;
		}
		size_t count = data.length() - index;
		if (count > size - 1)
			count = size - 1;
		memcpy(buffer, data.c_str() + index, count);
		buffer[count] = 0;
	}

	// On the Teensy an empty String that never held text is false; code relies on that,
	// e.g.  while (line = file.readStringUntil(newline))  stops at end of file.
	explicit operator bool() const { return !data.empty(); }

	std::string data;

	private:
	static int to_index(size_t position) {
		if (position == std::string::npos)
			return -1;
		return (int)position;
	}
	void set_integer(long value, unsigned char base) {
		if (base == 10) {
			data = std::to_string(value);
			return;
		}
		set_unsigned((unsigned long)value, base);
	}
	void set_unsigned(unsigned long value, unsigned char base) {
		char buffer[72];
		const char *digits = "0123456789ABCDEF";
		int position = sizeof(buffer) - 1;
		buffer[position] = 0;
		if (base < 2 || base > 16)
			base = 10;
		do {
			buffer[--position] = digits[value % base];
			value /= base;
		} while (value && position > 0);
		data = &buffer[position];
	}
	void set_float(double value, unsigned char decimals) {
		char buffer[64];
		snprintf(buffer, sizeof(buffer), "%.*f", (int)decimals, value);
		data = buffer;
	}
};

inline String operator+(const String &left, const String &right) { String result(left); result += right; return result; }
inline String operator+(const String &left, const char *right) { String result(left); result += right; return result; }
inline String operator+(const char *left, const String &right) { String result(left); result += right; return result; }
inline String operator+(const String &left, char right) { String result(left); result += right; return result; }
inline String operator+(const String &left, int right) { String result(left); result += right; return result; }
inline String operator+(const String &left, unsigned int right) { String result(left); result += right; return result; }
inline String operator+(const String &left, long right) { String result(left); result += right; return result; }
inline String operator+(const String &left, unsigned long right) { String result(left); result += right; return result; }
inline String operator+(const String &left, float right) { String result(left); result += right; return result; }
inline String operator+(const String &left, double right) { String result(left); result += right; return result; }
