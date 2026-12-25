// Desktop sim: the MIDI port API shared by Teensy's usbMIDI and USBHost_t36's MIDIDeviceBase.
//
// Every send*() funnels into send() / sendSysEx(), and incoming messages go through
// receive(), which sets getType()/getData1()... and calls the setHandle*() callbacks.
// The base class drops sends and reads nothing; usb_midi_class (below) overrides
// send(), sendSysEx() and read() to use Windows MIDI ports.
#pragma once

#include <cstdint>

class DesktopMIDIPort {
	public:
	enum MidiType {
		InvalidType = 0x00,
		NoteOff = 0x80,
		NoteOn = 0x90,
		AfterTouchPoly = 0xA0,
		ControlChange = 0xB0,
		ProgramChange = 0xC0,
		AfterTouchChannel = 0xD0,
		PitchBend = 0xE0,
		SystemExclusive = 0xF0,
		TimeCodeQuarterFrame = 0xF1,
		SongPosition = 0xF2,
		SongSelect = 0xF3,
		TuneRequest = 0xF6,
		Clock = 0xF8,
		Start = 0xFA,
		Continue = 0xFB,
		Stop = 0xFC,
		ActiveSensing = 0xFE,
		SystemReset = 0xFF,
	};
	enum { SYSEX_MAX_LEN = 290 };

	virtual ~DesktopMIDIPort() {}

	// --- the two outgoing funnels ---
	virtual void send(uint8_t type, uint8_t data1, uint8_t data2, uint8_t channel, uint8_t cable = 0) {}
	virtual void sendSysEx(uint32_t length, const uint8_t *data, bool has_term = false, uint8_t cable = 0) {}
	virtual void send_now() {}

	void sendNoteOff(uint8_t note, uint8_t velocity, uint8_t channel, uint8_t cable = 0) {
		send(NoteOff, note, velocity, channel, cable);
	}
	void sendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel, uint8_t cable = 0) {
		send(NoteOn, note, velocity, channel, cable);
	}
	bool trySendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel, uint8_t cable = 0) {
		sendNoteOn(note, velocity, channel, cable);
		return true;
	}
	void sendPolyPressure(uint8_t note, uint8_t pressure, uint8_t channel, uint8_t cable = 0) {
		send(AfterTouchPoly, note, pressure, channel, cable);
	}
	void sendAfterTouchPoly(uint8_t note, uint8_t pressure, uint8_t channel, uint8_t cable = 0) {
		send(AfterTouchPoly, note, pressure, channel, cable);
	}
	void sendControlChange(uint8_t control, uint8_t value, uint8_t channel, uint8_t cable = 0) {
		send(ControlChange, control, value, channel, cable);
	}
	void sendProgramChange(uint8_t program, uint8_t channel, uint8_t cable = 0) {
		send(ProgramChange, program, 0, channel, cable);
	}
	void sendAfterTouch(uint8_t pressure, uint8_t channel, uint8_t cable = 0) {
		send(AfterTouchChannel, pressure, 0, channel, cable);
	}
	void sendPitchBend(int value, uint8_t channel, uint8_t cable = 0) {
		if (value < -8192)
			value = -8192;
		else if (value > 8191)
			value = 8191;
		value += 8192;
		send(PitchBend, value & 0x7F, (value >> 7) & 0x7F, channel, cable);
	}
	void sendRealTime(uint8_t type, uint8_t cable = 0) {
		switch (type) {
			case Clock:
			case Start:
			case Continue:
			case Stop:
			case ActiveSensing:
			case SystemReset:
				send(type, 0, 0, 0, cable);
				break;
			default:
				break;
		}
	}
	void sendTimeCodeQuarterFrame(uint8_t type, uint8_t value, uint8_t cable = 0) {
		send(TimeCodeQuarterFrame, ((type & 0x07) << 4) | (value & 0x0F), 0, 0, cable);
	}
	void sendSongPosition(uint16_t beats, uint8_t cable = 0) {
		send(SongPosition, beats & 0x7F, (beats >> 7) & 0x7F, 0, cable);
	}
	void sendSongSelect(uint8_t song, uint8_t cable = 0) { send(SongSelect, song, 0, 0, cable); }
	void sendTuneRequest(uint8_t cable = 0) { send(TuneRequest, 0, 0, 0, cable); }
	void beginRpn(uint16_t number, uint8_t channel, uint8_t cable = 0) {
		sendControlChange(101, number >> 7, channel, cable);
		sendControlChange(100, number, channel, cable);
	}
	void sendRpnValue(uint16_t value, uint8_t channel, uint8_t cable = 0) {
		sendControlChange(6, value >> 7, channel, cable);
		sendControlChange(38, value, channel, cable);
	}
	void sendRpnIncrement(uint8_t amount, uint8_t channel, uint8_t cable = 0) { sendControlChange(96, amount, channel, cable); }
	void sendRpnDecrement(uint8_t amount, uint8_t channel, uint8_t cable = 0) { sendControlChange(97, amount, channel, cable); }
	void endRpn(uint8_t channel, uint8_t cable = 0) {
		sendControlChange(101, 0x7F, channel, cable);
		sendControlChange(100, 0x7F, channel, cable);
	}
	void beginNrpn(uint16_t number, uint8_t channel, uint8_t cable = 0) {
		sendControlChange(99, number >> 7, channel, cable);
		sendControlChange(98, number, channel, cable);
	}
	void sendNrpnValue(uint16_t value, uint8_t channel, uint8_t cable = 0) { sendRpnValue(value, channel, cable); }
	void sendNrpnIncrement(uint8_t amount, uint8_t channel, uint8_t cable = 0) { sendControlChange(96, amount, channel, cable); }
	void sendNrpnDecrement(uint8_t amount, uint8_t channel, uint8_t cable = 0) { sendControlChange(97, amount, channel, cable); }
	void endNrpn(uint8_t channel, uint8_t cable = 0) {
		sendControlChange(99, 0x7F, channel, cable);
		sendControlChange(98, 0x7F, channel, cable);
	}

	// --- incoming ---
	// Returns true when a message was received (and its handler called).
	virtual bool read(uint8_t channel = 0) { return false; }
	uint8_t getType() { return message_type; }
	uint8_t getCable() { return message_cable; }
	uint8_t getChannel() { return message_channel; }
	uint8_t getData1() { return message_data1; }
	uint8_t getData2() { return message_data2; }
	uint8_t *getSysExArray() { return message_sysex; }
	uint16_t getSysExArrayLength() { return message_sysex_length; }

	void setHandleNoteOff(void (*fptr)(uint8_t, uint8_t, uint8_t)) { handle_note_off = fptr; }
	void setHandleNoteOn(void (*fptr)(uint8_t, uint8_t, uint8_t)) { handle_note_on = fptr; }
	void setHandleVelocityChange(void (*fptr)(uint8_t, uint8_t, uint8_t)) { handle_velocity_change = fptr; }
	void setHandleAfterTouchPoly(void (*fptr)(uint8_t, uint8_t, uint8_t)) { handle_velocity_change = fptr; }
	void setHandleControlChange(void (*fptr)(uint8_t, uint8_t, uint8_t)) { handle_control_change = fptr; }
	void setHandleProgramChange(void (*fptr)(uint8_t, uint8_t)) { handle_program_change = fptr; }
	void setHandleAfterTouch(void (*fptr)(uint8_t, uint8_t)) { handle_after_touch = fptr; }
	void setHandleAfterTouchChannel(void (*fptr)(uint8_t, uint8_t)) { handle_after_touch = fptr; }
	void setHandlePitchChange(void (*fptr)(uint8_t, int)) { handle_pitch_change = fptr; }
	void setHandleSysEx(void (*fptr)(const uint8_t *, uint16_t, bool)) { handle_sysex_partial = fptr; }
	void setHandleSystemExclusive(void (*fptr)(const uint8_t *, uint16_t, bool)) { handle_sysex_partial = fptr; }
	void setHandleSystemExclusive(void (*fptr)(uint8_t *, unsigned int)) { handle_sysex_complete = fptr; }
	void setHandleTimeCodeQuarterFrame(void (*fptr)(uint8_t)) { handle_time_code = fptr; }
	void setHandleSongPosition(void (*fptr)(uint16_t)) { handle_song_position = fptr; }
	void setHandleSongSelect(void (*fptr)(uint8_t)) { handle_song_select = fptr; }
	void setHandleTuneRequest(void (*fptr)()) { handle_tune_request = fptr; }
	void setHandleClock(void (*fptr)()) { handle_clock = fptr; }
	void setHandleStart(void (*fptr)()) { handle_start = fptr; }
	void setHandleContinue(void (*fptr)()) { handle_continue = fptr; }
	void setHandleStop(void (*fptr)()) { handle_stop = fptr; }
	void setHandleActiveSensing(void (*fptr)()) { handle_active_sensing = fptr; }
	void setHandleSystemReset(void (*fptr)()) { handle_system_reset = fptr; }
	void setHandleRealTimeSystem(void (*fptr)(uint8_t)) { handle_realtime = fptr; }

	protected:
	// Stage 2: call this for each incoming short message (channel is 1-16, 0 for system).
	void receive(uint8_t type, uint8_t data1, uint8_t data2, uint8_t channel, uint8_t cable = 0) {
		message_type = type;
		message_data1 = data1;
		message_data2 = data2;
		message_channel = channel;
		message_cable = cable;
		switch (type) {
			case NoteOff:
				if (handle_note_off)
					handle_note_off(channel, data1, data2);
				break;
			case NoteOn:
				if (data2 == 0 && handle_note_off)
					handle_note_off(channel, data1, data2);
				else if (handle_note_on)
					handle_note_on(channel, data1, data2);
				break;
			case AfterTouchPoly:
				if (handle_velocity_change)
					handle_velocity_change(channel, data1, data2);
				break;
			case ControlChange:
				if (handle_control_change)
					handle_control_change(channel, data1, data2);
				break;
			case ProgramChange:
				if (handle_program_change)
					handle_program_change(channel, data1);
				break;
			case AfterTouchChannel:
				if (handle_after_touch)
					handle_after_touch(channel, data1);
				break;
			case PitchBend:
				if (handle_pitch_change)
					handle_pitch_change(channel, (int)((data1 & 0x7F) | ((data2 & 0x7F) << 7)) - 8192);
				break;
			case TimeCodeQuarterFrame:
				if (handle_time_code)
					handle_time_code(data1);
				break;
			case SongPosition:
				if (handle_song_position)
					handle_song_position((uint16_t)((data1 & 0x7F) | ((data2 & 0x7F) << 7)));
				break;
			case SongSelect:
				if (handle_song_select)
					handle_song_select(data1);
				break;
			case TuneRequest:
				if (handle_tune_request)
					handle_tune_request();
				break;
			case Clock:
				if (handle_clock)
					handle_clock();
				break;
			case Start:
				if (handle_start)
					handle_start();
				break;
			case Continue:
				if (handle_continue)
					handle_continue();
				break;
			case Stop:
				if (handle_stop)
					handle_stop();
				break;
			case ActiveSensing:
				if (handle_active_sensing)
					handle_active_sensing();
				break;
			case SystemReset:
				if (handle_system_reset)
					handle_system_reset();
				break;
			default:
				break;
		}
		if (type >= Clock && handle_realtime)
			handle_realtime(type);
	}

	uint8_t message_type = InvalidType;
	uint8_t message_cable = 0;
	uint8_t message_channel = 0;
	uint8_t message_data1 = 0;
	uint8_t message_data2 = 0;
	uint8_t message_sysex[SYSEX_MAX_LEN] = {};
	uint16_t message_sysex_length = 0;

	void (*handle_note_off)(uint8_t, uint8_t, uint8_t) = nullptr;
	void (*handle_note_on)(uint8_t, uint8_t, uint8_t) = nullptr;
	void (*handle_velocity_change)(uint8_t, uint8_t, uint8_t) = nullptr;
	void (*handle_control_change)(uint8_t, uint8_t, uint8_t) = nullptr;
	void (*handle_program_change)(uint8_t, uint8_t) = nullptr;
	void (*handle_after_touch)(uint8_t, uint8_t) = nullptr;
	void (*handle_pitch_change)(uint8_t, int) = nullptr;
	void (*handle_sysex_partial)(const uint8_t *, uint16_t, bool) = nullptr;
	void (*handle_sysex_complete)(uint8_t *, unsigned int) = nullptr;
	void (*handle_time_code)(uint8_t) = nullptr;
	void (*handle_song_position)(uint16_t) = nullptr;
	void (*handle_song_select)(uint8_t) = nullptr;
	void (*handle_tune_request)() = nullptr;
	void (*handle_clock)() = nullptr;
	void (*handle_start)() = nullptr;
	void (*handle_continue)() = nullptr;
	void (*handle_stop)() = nullptr;
	void (*handle_active_sensing)() = nullptr;
	void (*handle_system_reset)() = nullptr;
	void (*handle_realtime)(uint8_t) = nullptr;
};

// Teensy's own USB MIDI device link to the computer (the DAW).
// In the sim it's one Windows MIDI In port and one Out port (desktop_midi_winmm.cpp);
// all four USB cables share them.
class usb_midi_class : public DesktopMIDIPort {
	public:
	void send(uint8_t type, uint8_t data1, uint8_t data2, uint8_t channel, uint8_t cable = 0) override;
	void sendSysEx(uint32_t length, const uint8_t *data, bool has_term = false, uint8_t cable = 0) override;
	bool read(uint8_t channel = 0) override;
};
extern usb_midi_class usbMIDI;
