#pragma once

// What happened in the last settings load: how many lines were applied, skipped
// (settings that no longer exist) or failed, and which lines and why. Used for the
// message after loading a snapshot, and by the `loadreport` console command.

#include <stdint.h>
#include <stddef.h>
#include <shared_debug.h>
#include "saveloadlib.h"

// how many failed lines are kept (more are counted, but not kept)
#define LOAD_REPORT_MAX_LINES 32
// longer lines are cut short
#define LOAD_REPORT_LINE_SIZE 96

enum class LoadOutcome : uint8_t {
	LOADED,         // everything applied, or unchanged
	SKIPPED_SOME,   // applied, but some settings in the file no longer exist
	FAILED,         // some lines couldn't be applied, or the file is missing or unreadable
	BUSY,           // another load was still running, so nothing was loaded
};

struct LoadReportLine {
	SL_LoadFailure reason;
	char text[LOAD_REPORT_LINE_SIZE];
};

class LoadReport {
	public:
		// starts a new report; what is eg "snapshot 4:3"
		void begin(const char *what);

		// for sl_load_best_effort_from_file_into(); context is the LoadReport
		static void failure_callback(const char *line, SL_LoadFailure reason, void *context);

		void finish(const SL_LoadReport &report);
		void finish_busy();

		LoadOutcome outcome() const;
		bool ok() const {
			const LoadOutcome result = outcome();
			return result == LoadOutcome::LOADED || result == LoadOutcome::SKIPPED_SOME;
		}

		// short, for the menu message: "Loaded 3, 12 skipped", "Load 3: 2 failed"...
		void format_message(int slot, char *output, size_t size) const;

		// the counts and every kept line, to the serial console
		void print() const;

		size_t applied = 0;
		size_t unchanged = 0;
		size_t skipped = 0;     // settings that no longer exist
		size_t failed = 0;      // everything else that wasn't applied
		bool file_found = false;
		bool read_ok = false;
		bool busy = false;

	private:
		char what[32] = "";
		size_t line_count = 0;      // all failed lines, including those not kept
		void add_line(const char *line, SL_LoadFailure reason);
};

extern LoadReport last_load_report;

// ---- serial console ----

inline void print_load_report_console_help() {
	Serial_println("    loadreport - Show the last snapshot load: counts, and which lines weren't applied and why");
}

inline void execute_load_report_console_command() {
	last_load_report.print();
}
