// Desktop sim: program entry point.  Runs setup() once, then loop() forever,
// the way the Teensy core does.
//
// Options:
//   --port N      TCP port for Serial / the remote viewer (default 7777)
//   --sd DIR      folder that stands in for the SD card (default sd_card_files)
//   --midi-in NAME / --midi-out NAME   Windows MIDI ports for usbMIDI (else the saved choice)
//   --list-midi   print the Windows MIDI ports and exit
#ifdef DESKTOP_SIM

#include <Arduino.h>
#include <uClock.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "desktop_midi_ports.h"
#include "desktop_sd.h"

static const uint16_t default_port = 7777;

void desktop_install_crash_handler();	// kipple-replicant
void desktop_midi_add_menu_page();	// desktop_midi_menu.cpp

#include "desktop_hooks.h"

// The desktop sim has no knobs of its own yet (the browser's are in web/src/web_penfield.cpp)
void desktop_setup_parameter_inputs() {
}

int main(int argc, char **argv) {
	uint16_t port = default_port;
	const char *sd_folder = "sd_card_files";
	const char *midi_in = nullptr;
	const char *midi_out = nullptr;

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--port") == 0 && i + 1 < argc)
			port = (uint16_t)atoi(argv[++i]);
		else if (strcmp(argv[i], "--sd") == 0 && i + 1 < argc)
			sd_folder = argv[++i];
		else if (strcmp(argv[i], "--midi-in") == 0 && i + 1 < argc)
			midi_in = argv[++i];
		else if (strcmp(argv[i], "--midi-out") == 0 && i + 1 < argc)
			midi_out = argv[++i];
		else if (strcmp(argv[i], "--list-midi") == 0) {
			desktop_midi_print_ports();
			return 0;
		}
		else
			fprintf(stderr, "[desktop] ignoring unknown option %s\n", argv[i]);
	}

	// no buffering surprises when piping the log to a file
	setvbuf(stdout, nullptr, _IONBF, 0);
	desktop_install_crash_handler();

	desktop_sd_set_root(sd_folder);
	// ports from the command line win; the rest come from the saved choice
	if (midi_in)
		desktop_midi_open_input(midi_in);
	if (midi_out)
		desktop_midi_open_output(midi_out);
	desktop_midi_load_config(midi_in != nullptr, midi_out != nullptr);
	if (!desktop_serial_begin(port))
		return 1;

	setup();
	desktop_midi_add_menu_page();
	for (;;) {
		desktop_serial_poll();
		loop();
		// uClock is in software-timer mode: it ticks when we call run()
		uClock.run();
	}
	return 0;
}

#endif
