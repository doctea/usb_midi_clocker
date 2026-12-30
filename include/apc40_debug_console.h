#pragma once

// Serial console commands for probing how the APC40 mkII really responds to LED and ring messages.
// Each command sends raw messages so the hardware behaviour can be checked against the protocol PDF.
// See docs/apc40-probe-checklist.md for what to run and what to look for.

#include "Config.h"

#ifdef ENABLE_APC40MKII
	#include "behaviours/behaviour_apc40mkii.h"
#endif

#ifdef ENABLE_APC40_PROBE

#include <stdio.h>
#include <string.h>
#include <shared_debug.h>

namespace apc40_probe {

	constexpr uint8_t pad_count = 40;
	constexpr uint8_t pads_per_row = 8;
	constexpr uint8_t top_row_first_note = 32;		// clip pads: top row is notes 32-39, bottom row 0-7
	constexpr uint8_t scene_launch_first_note = 82;
	constexpr uint8_t scene_launch_count = 5;

	// RGB pad/scene-launch effects are selected by MIDI channel (protocol v1.2, "RGB LEDs Type")
	constexpr uint8_t channel_solid = 0;
	constexpr uint8_t channel_flash_first = 1;		// 1-5: flash once at 1/24, 1/16, 1/8, 1/4, 1/2
	constexpr uint8_t channel_pulse_first = 6;		// 6-10: pulse
	constexpr uint8_t channel_blink_first = 11;		// 11-15: blink
	constexpr uint8_t effect_rate_count = 5;

	constexpr uint8_t colour_red = 5;
	constexpr uint8_t colour_green = 21;
	constexpr uint8_t solid_chart_colours[pads_per_row] = {5, 9, 13, 21, 33, 45, 53, 3};

	// per-track buttons: channel selects the track (0-7)
	struct NamedNote {
		const char* name;
		uint8_t note;
	};
	constexpr NamedNote strip_buttons[] = {
		{"rec", 48},
		{"solo", 49},
		{"act", 50},
		{"sel", 51},
		{"stop", 52},
		{"ab", 66}
	};
	constexpr uint8_t strip_velocities[pads_per_row] = {0, 1, 2, 3, 4, 5, 6, 127};

	// single buttons that the protocol lists as having an LED
	constexpr uint8_t single_buttons[] = {
		58, 59, 60, 61, 62, 63, 64, 65,		// device section buttons 1-8
		80,									// master
		87, 88, 89,							// pan, sends, user
		90,									// metronome
		91, 93, 102,						// play, record, session
		103									// bank (not in the protocol's LED table)
	};

	constexpr uint8_t device_ring_value_first_cc = 16;
	constexpr uint8_t device_ring_style_first_cc = 24;
	constexpr uint8_t track_ring_value_first_cc = 48;
	constexpr uint8_t track_ring_style_first_cc = 56;
	constexpr uint8_t ring_count = 8;

	constexpr uint8_t introduction_message_id = 0x60;
	constexpr uint8_t first_mode_id = 0x40;		// mode 0 = 0x40, 1 = 0x41, 2 = 0x42

	inline APC40Device* device() {
		if (behaviour_apc40mkii == nullptr || !behaviour_apc40mkii->is_connected())
			return nullptr;
		return &behaviour_apc40mkii->get_probe_device();
	}

	inline void note(APC40Device& apc, uint8_t channel, uint8_t note_number, uint8_t velocity) {
		if (velocity == 0)
			apc.sendNoteOff(note_number, 0, channel);
		else
			apc.sendNoteOn(note_number, velocity, channel);
	}

	inline uint8_t top_row_pad_note(uint8_t row, uint8_t column) {
		return top_row_first_note - row * pads_per_row + column;
	}

	// Top row: solid colours. Rows 2-4: red primary with a green flash / pulse / blink at each rate (columns 1-5).
	// Row 5: blink at each rate with no primary colour sent first. Scene Launch 1-5: solid, flash, pulse, blink, blink-only.
	inline void show_pad_chart(APC40Device& apc) {
		for (uint8_t column = 0; column < pads_per_row; ++column)
			note(apc, channel_solid, top_row_pad_note(0, column), solid_chart_colours[column]);

		const uint8_t effect_first_channels[] = {channel_flash_first, channel_pulse_first, channel_blink_first};
		for (uint8_t effect = 0; effect < 3; ++effect) {
			for (uint8_t rate = 0; rate < effect_rate_count; ++rate) {
				const uint8_t pad = top_row_pad_note(effect + 1, rate);
				note(apc, channel_solid, pad, colour_red);
				note(apc, effect_first_channels[effect] + rate, pad, colour_green);
			}
		}
		for (uint8_t rate = 0; rate < effect_rate_count; ++rate)
			note(apc, channel_blink_first + rate, top_row_pad_note(4, rate), colour_green);

		const uint8_t scene_channels[scene_launch_count] = {
			channel_solid,
			channel_flash_first + 3,
			channel_pulse_first + 3,
			channel_blink_first + 3,
			channel_blink_first + 3
		};
		for (uint8_t scene = 0; scene < scene_launch_count; ++scene) {
			const uint8_t scene_note = scene_launch_first_note + scene;
			if (scene < scene_launch_count - 1)
				note(apc, channel_solid, scene_note, colour_red);
			if (scene > 0)
				note(apc, scene_channels[scene], scene_note, colour_green);
		}
	}

	// Lights one strip button on tracks 1-8 with velocities 0, 1, 2, 3, 4, 5, 6, 127.
	inline bool show_strip_velocities(APC40Device& apc, const char* button_name) {
		for (const NamedNote& button : strip_buttons) {
			if (strcmp(button.name, button_name) != 0)
				continue;
			for (uint8_t track = 0; track < pads_per_row; ++track)
				note(apc, track, button.note, strip_velocities[track]);
			return true;
		}
		return false;
	}

	inline void set_single_buttons(APC40Device& apc, uint8_t velocity) {
		for (uint8_t button_note : single_buttons)
			note(apc, channel_solid, button_note, velocity);
	}

	// Sets every ring of one row to a style, with values spread 0..127 left to right.
	inline void show_rings(APC40Device& apc, bool device_row, uint8_t style) {
		uint8_t value_first_cc = track_ring_value_first_cc;
		uint8_t style_first_cc = track_ring_style_first_cc;
		if (device_row) {
			value_first_cc = device_ring_value_first_cc;
			style_first_cc = device_ring_style_first_cc;
		}
		for (uint8_t ring = 0; ring < ring_count; ++ring) {
			const uint8_t value = static_cast<uint8_t>((ring * 127) / (ring_count - 1));
			apc.sendCC(style_first_cc + ring, style, channel_solid);
			apc.sendCC(value_first_cc + ring, value, channel_solid);
		}
	}

	inline void clear_leds(APC40Device& apc) {
		for (uint8_t pad = 0; pad < pad_count; ++pad)
			note(apc, channel_solid, pad, 0);
		for (uint8_t scene = 0; scene < scene_launch_count; ++scene)
			note(apc, channel_solid, scene_launch_first_note + scene, 0);
		for (const NamedNote& button : strip_buttons) {
			for (uint8_t track = 0; track < pads_per_row; ++track)
				note(apc, track, button.note, 0);
		}
		set_single_buttons(apc, 0);
	}

	inline void send_introduction(APC40Device& apc, uint8_t mode) {
		const uint8_t introduction[] = {static_cast<uint8_t>(first_mode_id + mode), 0x09, 0x07, 0x01};
		apc.send_sysex_command(introduction_message_id, sizeof(introduction), introduction);
	}

	inline bool parse_on_off(const char* text, bool& value) {
		if (strcmp(text, "on") == 0) {
			value = true;
			return true;
		}
		if (strcmp(text, "off") == 0) {
			value = false;
			return true;
		}
		return false;
	}

	inline void print_help() {
		Serial_println("  == apc40 probe commands (see docs/apc40-probe-checklist.md) ==");
		Serial_println("    apc status - connection, hold and clock state");
		Serial_println("    apc scene - the last button press received, and what became of the last Scene Launch press");
		Serial_println("    apc hold <on|off> - stop Nexus6 redrawing APC40 LEDs/rings while probing");
		Serial_println("    apc clock <on|off> - send MIDI clock (with Start/Stop) to the APC40");
		Serial_println("    apc mode <0|1|2> - resend the introduction in this mode");
		Serial_println("    apc clear - turn off pad and button LEDs");
		Serial_println("    apc pads - pad and Scene Launch effect chart");
		Serial_println("    apc strip <rec|solo|act|sel|stop|ab> - that button on tracks 1-8 at velocities 0,1,2,3,4,5,6,127");
		Serial_println("    apc buttons <velocity> - set every single-colour button LED");
		Serial_println("    apc rings <device|track> <style 0-3> - set a row of rings to a style, values 0..127");
		Serial_println("    apc note <channel 0-15> <note> <velocity> - raw note on (velocity 0 = note off)");
		Serial_println("    apc cc <channel 0-15> <cc> <value> - raw control change");
	}

	inline bool execute(const char* subcommand, const char* arguments) {
		if (subcommand[0] == '\0' || strcmp(subcommand, "help") == 0) {
			print_help();
			return true;
		}
		if (behaviour_apc40mkii == nullptr) {
			Serial_println("apc: no APC40 behaviour");
			return true;
		}

		if (strcmp(subcommand, "status") == 0) {
			Serial_printf(
				"apc: connected=%i hold=%i clock=%i\n",
				behaviour_apc40mkii->is_connected() ? 1 : 0,
				behaviour_apc40mkii->probe_hold ? 1 : 0,
				behaviour_apc40mkii->probe_clock ? 1 : 0
			);
			return true;
		}
		#ifdef ENABLE_PROGRESSION
			if (strcmp(subcommand, "scene") == 0) {
				behaviour_apc40mkii->print_scene_buttons();
				return true;
			}
		#endif
		if (strcmp(subcommand, "hold") == 0) {
			bool hold = false;
			if (!parse_on_off(arguments, hold)) {
				Serial_println("Usage: apc hold <on|off>");
				return true;
			}
			behaviour_apc40mkii->probe_hold = hold;
			Serial_printf("apc: hold %s\n", hold ? "on" : "off");
			return true;
		}

		APC40Device* apc = device();
		if (apc == nullptr) {
			Serial_println("apc: APC40 not connected");
			return true;
		}

		if (strcmp(subcommand, "clock") == 0) {
			bool clock = false;
			if (!parse_on_off(arguments, clock)) {
				Serial_println("Usage: apc clock <on|off>");
				return true;
			}
			behaviour_apc40mkii->set_probe_clock(clock);
			Serial_printf("apc: clock %s\n", clock ? "on" : "off");
			return true;
		}
		if (strcmp(subcommand, "mode") == 0) {
			int mode = -1;
			if (sscanf(arguments, "%i", &mode) != 1 || mode < 0 || mode > 2) {
				Serial_println("Usage: apc mode <0|1|2>");
				return true;
			}
			send_introduction(*apc, static_cast<uint8_t>(mode));
			Serial_printf("apc: sent introduction for mode %i\n", mode);
			return true;
		}
		if (strcmp(subcommand, "clear") == 0) {
			clear_leds(*apc);
			Serial_println("apc: cleared pad and button LEDs");
			return true;
		}
		if (strcmp(subcommand, "pads") == 0) {
			show_pad_chart(*apc);
			Serial_println("apc: pad chart sent");
			return true;
		}
		if (strcmp(subcommand, "strip") == 0) {
			if (!show_strip_velocities(*apc, arguments)) {
				Serial_println("Usage: apc strip <rec|solo|act|sel|stop|ab>");
				return true;
			}
			Serial_printf("apc: %s on tracks 1-8 = velocities 0,1,2,3,4,5,6,127\n", arguments);
			return true;
		}
		if (strcmp(subcommand, "buttons") == 0) {
			int velocity = -1;
			if (sscanf(arguments, "%i", &velocity) != 1 || velocity < 0 || velocity > 127) {
				Serial_println("Usage: apc buttons <velocity 0-127>");
				return true;
			}
			set_single_buttons(*apc, static_cast<uint8_t>(velocity));
			Serial_printf("apc: single-colour buttons set to velocity %i\n", velocity);
			return true;
		}
		if (strcmp(subcommand, "rings") == 0) {
			char row[16] = "";
			int style = -1;
			if (
				sscanf(arguments, "%15s %i", row, &style) != 2
				|| style < 0
				|| style > 127
				|| (strcmp(row, "device") != 0 && strcmp(row, "track") != 0)
			) {
				Serial_println("Usage: apc rings <device|track> <style 0-3>");
				return true;
			}
			show_rings(*apc, strcmp(row, "device") == 0, static_cast<uint8_t>(style));
			Serial_printf("apc: %s rings set to style %i\n", row, style);
			return true;
		}
		if (strcmp(subcommand, "note") == 0 || strcmp(subcommand, "cc") == 0) {
			int channel = -1;
			int number = -1;
			int value = -1;
			if (
				sscanf(arguments, "%i %i %i", &channel, &number, &value) != 3
				|| channel < 0 || channel > 15
				|| number < 0 || number > 127
				|| value < 0 || value > 127
			) {
				Serial_printf("Usage: apc %s <channel 0-15> <number 0-127> <value 0-127>\n", subcommand);
				return true;
			}
			if (strcmp(subcommand, "note") == 0)
				note(*apc, channel, number, value);
			else
				apc->sendCC(number, value, channel);
			Serial_printf("apc: sent %s ch=%i number=%i value=%i\n", subcommand, channel, number, value);
			return true;
		}

		Serial_printf("apc: unknown command '%s'\n", subcommand);
		print_help();
		return true;
	}

}

#endif
