#include <Arduino.h>
#include "Config.h"

#include "load_report.h"

LoadReport last_load_report;

// kept out of the fast RAM: only read when something went wrong
DMAMEM static LoadReportLine load_report_lines[LOAD_REPORT_MAX_LINES];

void LoadReport::begin(const char *what) {
	snprintf(this->what, sizeof(this->what), "%s", what);
	applied = 0;
	unchanged = 0;
	skipped = 0;
	failed = 0;
	file_found = false;
	read_ok = false;
	busy = false;
	line_count = 0;
}

void LoadReport::failure_callback(const char *line, SL_LoadFailure reason, void *context) {
	static_cast<LoadReport *>(context)->add_line(line, reason);
}

void LoadReport::add_line(const char *line, SL_LoadFailure reason) {
	if (line_count < LOAD_REPORT_MAX_LINES) {
		LoadReportLine &kept = load_report_lines[line_count];
		kept.reason = reason;
		snprintf(kept.text, sizeof(kept.text), "%s", line);
	}
	// nothing printed here: printing each line during the load slowed it down a lot
	line_count++;
}

void LoadReport::finish(const SL_LoadReport &report) {
	applied = report.applied;
	unchanged = report.unchanged;
	skipped = report.unresolved;
	failed = report.failed - report.unresolved;
	file_found = report.opened;
	read_ok = report.read_ok;
}

void LoadReport::finish_busy() {
	busy = true;
}

LoadOutcome LoadReport::outcome() const {
	if (busy) return LoadOutcome::BUSY;
	if (!read_ok || failed > 0) return LoadOutcome::FAILED;
	if (skipped > 0) return LoadOutcome::SKIPPED_SOME;

	return LoadOutcome::LOADED;
}

void LoadReport::format_message(int slot, char *output, size_t size) const {
	switch (outcome()) {
		case LoadOutcome::BUSY:
			snprintf(output, size, "Load %i: busy", slot);
			return;
		case LoadOutcome::SKIPPED_SOME:
			snprintf(output, size, "Loaded %i, %u skipped", slot, (unsigned)skipped);
			return;
		case LoadOutcome::LOADED:
			snprintf(output, size, "Loaded %i", slot);
			return;
		case LoadOutcome::FAILED:
			break;
	}

	if (!file_found)
		snprintf(output, size, "Load %i: no file", slot);
	else if (!read_ok)
		snprintf(output, size, "Load %i: read error", slot);
	else
		snprintf(output, size, "Load %i: %u failed", slot, (unsigned)failed);
}

void LoadReport::print() const {
	if (what[0] == '\0') {
		Serial_println("No load since startup.");
		return;
	}

	Serial_printf("Last load: %s\n", what);
	if (busy) {
		Serial_println("  Not loaded: another load was still running.");
		return;
	}
	if (!file_found) {
		Serial_println("  File not found.");
		return;
	}

	Serial_printf(
		"  %u applied, %u unchanged, %u skipped (settings that no longer exist), %u failed%s\n",
		(unsigned)applied,
		(unsigned)unchanged,
		(unsigned)skipped,
		(unsigned)failed,
		read_ok ? "" : ", and the file wasn't read to the end"
	);

	size_t kept = line_count;
	if (kept > LOAD_REPORT_MAX_LINES)
		kept = LOAD_REPORT_MAX_LINES;
	for (size_t i = 0 ; i < kept ; i++)
		Serial_printf("  %-24s %s\n", sl_load_failure_name(load_report_lines[i].reason), load_report_lines[i].text);
	if (line_count > kept)
		Serial_printf("  ...and %u more lines not shown\n", (unsigned)(line_count - kept));
}
