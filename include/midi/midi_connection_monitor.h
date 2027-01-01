#pragma once

#include "midi/midi_connection_note_state.h"
#include "midi/midi_note_diagnostics.h"

// One UI-owned recorder; the serial trace keeps its own filters and history.
class MIDIConnectionMonitor : public MIDINoteEventObserver {
public:
	static constexpr uint16_t CAPACITY = 32;

	struct HistorySnapshot {
		MIDINoteTraceEvent events[CAPACITY];
		uint16_t count = 0;
		uint32_t overwritten = 0;
		bool frozen = false;
	};

	struct HeldSnapshot {
		uint16_t count = 0;
		uint16_t total = 0;
	};

	void open(source_id_t source, target_id_t target) {
		MIDI_NOTE_DIAGNOSTIC_ATOMIC {
			source_id = source;
			target_id = target;
			opened = true;
			frozen = false;
			next = used = 0;
			overwritten = 0;
		}
	}

	void close() {
		MIDI_NOTE_DIAGNOSTIC_ATOMIC {
			opened = false;
		}
	}

	void set_frozen(bool value) {
		MIDI_NOTE_DIAGNOSTIC_ATOMIC {
			frozen = value;
		}
	}

	void clear() {
		MIDI_NOTE_DIAGNOSTIC_ATOMIC {
			next = used = 0;
			overwritten = 0;
		}
	}

	bool accepts(int source, int target) const override {
		return opened
			&& !frozen
			&& source_id >= 0
			&& target_id >= 0
			&& source == source_id
			&& target == target_id;
	}

	void record(const MIDINoteTraceEvent &event) override {
		MIDI_NOTE_DIAGNOSTIC_ATOMIC {
			if (!accepts(event.source, event.target))
				return;

			if (
				event.kind == MIDINoteTraceKind::DISPATCH_ON
				|| event.kind == MIDINoteTraceKind::DISPATCH_OFF
			) {
				return;
			}

			events[next] = event;
			next = (next + 1) % CAPACITY;
			if (used < CAPACITY) {
				++used;
			} else {
				++overwritten;
			}
		}
	}

	void copy_history(HistorySnapshot &result) const {
		MIDI_NOTE_DIAGNOSTIC_ATOMIC {
			result.count = used;
			result.overwritten = overwritten;
			result.frozen = frozen;
			for (uint16_t index = 0; index < used; ++index) {
				result.events[index] =
					events[(next + CAPACITY - used + index) % CAPACITY];
			}
		}
	}

	HeldSnapshot copy_held(
		const MIDIConnectionNoteState &ledger,
		MIDIConnectionNoteState::entry_t *output,
		uint16_t capacity
	) const {
		HeldSnapshot result;
		MIDI_NOTE_DIAGNOSTIC_ATOMIC {
			if (!opened || source_id < 0 || target_id < 0)
				return result;

			for (const auto &entry : ledger.entries) {
				if (
					!entry.occupied
					|| entry.source_id != source_id
					|| entry.target_id != target_id
				) {
					continue;
				}
				++result.total;
				if (output != nullptr && result.count < capacity) {
					output[result.count++] = entry;
				}
			}
		}
		return result;
	}

private:
	MIDINoteTraceEvent events[CAPACITY];
	source_id_t source_id = -1;
	target_id_t target_id = -1;
	volatile bool opened = false;
	volatile bool frozen = false;
	uint16_t next = 0;
	uint16_t used = 0;
	uint32_t overwritten = 0;
};
