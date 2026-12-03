// Desktop sim: usbMIDI on Windows MIDI ports (WinMM).
//
// Out: each message goes straight to midiOutShortMsg.
// In: WinMM calls us on its own thread, so incoming messages are queued there and
// handed to the firmware's handlers by usbMIDI.read() on the main thread, as on the Teensy.
#ifdef DESKTOP_SIM

// no Arduino.h here: its macros clash with the Windows headers
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <string>

#include "desktop_midi.h"
#include "desktop_midi_ports.h"
#include "desktop_sd.h"

static HMIDIIN input_handle = nullptr;
static HMIDIOUT output_handle = nullptr;
static std::string input_name;
static std::string output_name;

// --- incoming queue: filled by the WinMM thread, emptied by usbMIDI.read() ---

static const unsigned queue_size = 4096;
static uint32_t queue[queue_size];
static unsigned queue_head = 0, queue_tail = 0;
static unsigned queue_dropped = 0;
static SRWLOCK queue_lock = SRWLOCK_INIT;

static void CALLBACK on_midi_in(HMIDIIN, UINT message, DWORD_PTR, DWORD_PTR param1, DWORD_PTR) {
	if (message != MIM_DATA)
		return;		// SysEx (MIM_LONGDATA) isn't supported: no buffers are given to WinMM
	AcquireSRWLockExclusive(&queue_lock);
	const unsigned next = (queue_head + 1) % queue_size;
	if (next == queue_tail)
		queue_dropped++;
	else {
		queue[queue_head] = (uint32_t)param1;
		queue_head = next;
	}
	ReleaseSRWLockExclusive(&queue_lock);
}

static bool pop_message(uint32_t &packed) {
	AcquireSRWLockExclusive(&queue_lock);
	const bool found = queue_tail != queue_head;
	if (found) {
		packed = queue[queue_tail];
		queue_tail = (queue_tail + 1) % queue_size;
	}
	ReleaseSRWLockExclusive(&queue_lock);
	return found;
}

// --- usbMIDI ---

void usb_midi_class::send(uint8_t type, uint8_t data1, uint8_t data2, uint8_t channel, uint8_t cable) {
	if (!output_handle)
		return;
	// channel messages carry the channel (1-16) in the status byte; system messages don't
	const uint8_t status = type < SystemExclusive ? (uint8_t)((type & 0xF0) | ((channel ? channel - 1 : 0) & 0x0F)) : type;
	midiOutShortMsg(output_handle, status | ((data1 & 0x7F) << 8) | ((data2 & 0x7F) << 16));
}

void usb_midi_class::sendSysEx(uint32_t length, const uint8_t *data, bool has_term, uint8_t cable) {
	static bool warned = false;
	if (!warned) {
		printf("[desktop] MIDI: SysEx isn't supported in the sim; dropping it\n");
		warned = true;
	}
}

bool usb_midi_class::read(uint8_t channel) {
	uint32_t packed;
	if (!pop_message(packed))
		return false;
	const uint8_t status = packed & 0xFF;
	const uint8_t data1 = (packed >> 8) & 0x7F;
	const uint8_t data2 = (packed >> 16) & 0x7F;
	if (status >= SystemExclusive)
		receive(status, data1, data2, 0);
	else
		receive(status & 0xF0, data1, data2, (status & 0x0F) + 1);
	return true;
}

// --- choosing ports ---

std::vector<std::string> desktop_midi_list_inputs() {
	std::vector<std::string> names;
	const UINT count = midiInGetNumDevs();
	for (UINT i = 0; i < count; i++) {
		MIDIINCAPSA caps;
		if (midiInGetDevCapsA(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR)
			names.push_back(caps.szPname);
	}
	return names;
}

std::vector<std::string> desktop_midi_list_outputs() {
	std::vector<std::string> names;
	const UINT count = midiOutGetNumDevs();
	for (UINT i = 0; i < count; i++) {
		MIDIOUTCAPSA caps;
		if (midiOutGetDevCapsA(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR)
			names.push_back(caps.szPname);
	}
	return names;
}

static std::string lower(std::string text) {
	std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return (char)tolower(c); });
	return text;
}

// index of the port called name: an exact match, else the first containing it (any case); -1 if none
static int find_port(const std::vector<std::string> &names, const std::string &name) {
	for (size_t i = 0; i < names.size(); i++)
		if (names[i] == name)
			return (int)i;
	for (size_t i = 0; i < names.size(); i++)
		if (lower(names[i]).find(lower(name)) != std::string::npos)
			return (int)i;
	return -1;
}

static void close_input() {
	if (!input_handle)
		return;
	midiInStop(input_handle);
	midiInReset(input_handle);
	midiInClose(input_handle);
	input_handle = nullptr;
	input_name.clear();
}

static void close_output() {
	if (!output_handle)
		return;
	midiOutReset(output_handle);
	midiOutClose(output_handle);
	output_handle = nullptr;
	output_name.clear();
}

bool desktop_midi_open_input(const std::string &name) {
	close_input();
	if (name.empty())
		return true;
	const std::vector<std::string> names = desktop_midi_list_inputs();
	const int index = find_port(names, name);
	if (index < 0) {
		printf("[desktop] MIDI: no input port called '%s'\n", name.c_str());
		return false;
	}
	if (midiInOpen(&input_handle, index, (DWORD_PTR)on_midi_in, 0, CALLBACK_FUNCTION) != MMSYSERR_NOERROR) {
		printf("[desktop] MIDI: couldn't open input '%s' (is another program using it?)\n", names[index].c_str());
		input_handle = nullptr;
		return false;
	}
	midiInStart(input_handle);
	input_name = names[index];
	printf("[desktop] MIDI in: %s\n", input_name.c_str());
	return true;
}

bool desktop_midi_open_output(const std::string &name) {
	close_output();
	if (name.empty())
		return true;
	const std::vector<std::string> names = desktop_midi_list_outputs();
	const int index = find_port(names, name);
	if (index < 0) {
		printf("[desktop] MIDI: no output port called '%s'\n", name.c_str());
		return false;
	}
	if (midiOutOpen(&output_handle, index, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
		printf("[desktop] MIDI: couldn't open output '%s' (is another program using it?)\n", names[index].c_str());
		output_handle = nullptr;
		return false;
	}
	output_name = names[index];
	printf("[desktop] MIDI out: %s\n", output_name.c_str());
	return true;
}

const std::string &desktop_midi_input_name() {
	return input_name;
}

const std::string &desktop_midi_output_name() {
	return output_name;
}

static std::string config_path() {
	return std::string(desktop_sd_root()) + "/desktop_midi.txt";
}

void desktop_midi_load_config(bool skip_input, bool skip_output) {
	std::ifstream file(config_path());
	std::string line;
	while (std::getline(file, line)) {
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (!skip_input && line.rfind("in=", 0) == 0)
			desktop_midi_open_input(line.substr(3));
		else if (!skip_output && line.rfind("out=", 0) == 0)
			desktop_midi_open_output(line.substr(4));
	}
}

void desktop_midi_save_config() {
	std::ofstream file(config_path());
	file << "in=" << input_name << "\n" << "out=" << output_name << "\n";
}

void desktop_midi_print_ports() {
	printf("MIDI inputs:\n");
	for (const std::string &name : desktop_midi_list_inputs())
		printf("  %s\n", name.c_str());
	printf("MIDI outputs:\n");
	for (const std::string &name : desktop_midi_list_outputs())
		printf("  %s\n", name.c_str());
}

void desktop_midi_close_all() {
	close_input();
	close_output();
}

#endif
