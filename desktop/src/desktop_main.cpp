// Desktop sim: program entry point.  Runs setup() once, then loop() forever,
// the way the Teensy core does.
//
// Options:
//   --port N      TCP port for Serial / the remote viewer (default 7777)
//   --sd DIR      folder that stands in for the SD card (default sd_card_files)
#ifdef DESKTOP_SIM

#include <Arduino.h>
#include <uClock.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "desktop_sd.h"

static const uint16_t default_port = 7777;

void desktop_install_crash_handler();	// desktop_crash.cpp

int main(int argc, char **argv) {
	uint16_t port = default_port;
	const char *sd_folder = "sd_card_files";

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--port") == 0 && i + 1 < argc)
			port = (uint16_t)atoi(argv[++i]);
		else if (strcmp(argv[i], "--sd") == 0 && i + 1 < argc)
			sd_folder = argv[++i];
		else
			fprintf(stderr, "[desktop] ignoring unknown option %s\n", argv[i]);
	}

	// no buffering surprises when piping the log to a file
	setvbuf(stdout, nullptr, _IONBF, 0);
	desktop_install_crash_handler();

	desktop_sd_set_root(sd_folder);
	if (!desktop_serial_begin(port))
		return 1;

	setup();
	for (;;) {
		desktop_serial_poll();
		loop();
		// uClock is in software-timer mode: it ticks when we call run()
		uClock.run();
	}
	return 0;
}

#endif
