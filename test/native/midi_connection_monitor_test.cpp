#include <cassert>
#include "midi/midi_connection_monitor.h"

static MIDINoteTraceEvent note(int source, int target, int pitch) {
	MIDINoteTraceEvent event;
	event.source = source;
	event.target = target;
	event.input_pitch = pitch;
	event.output_pitch = pitch + 1;
	event.kind = MIDINoteTraceKind::PAIRED_ON;
	return event;
}

int main() {
	MIDIConnectionMonitor monitor;
	MIDIConnectionMonitor::HistorySnapshot history;
	assert(!monitor.accepts(0, 1));
	monitor.open(0, 1);
	monitor.record(note(1, 1, 60));
	monitor.record(note(0, 2, 60));
	monitor.record(note(0, -1, 60));
	monitor.record(note(-1, -1, 60));
	monitor.copy_history(history);
	assert(history.count == 0);

	for (int index = 0; index < 35; ++index)
		monitor.record(note(0, 1, index));
	monitor.copy_history(history);
	assert(history.count == 32 && history.overwritten == 3);
	assert(history.events[0].input_pitch == 3);
	assert(history.events[31].input_pitch == 34);

	MIDIConnectionNoteState ledger;
	assert(ledger.record(0, 1, 60, 1, 61, 2, 100, true));
	assert(ledger.record(0, 1, 62, 3, 61, 2, 90, true));
	assert(ledger.record(1, 1, 64, 1, 65, 1, 100, true));
	assert(ledger.record(0, 1, 63, 1, -1, 1, 100, false));
	MIDIConnectionNoteState::entry_t held[3];
	auto snapshot = monitor.copy_held(ledger, held, 3);
	assert(snapshot.count == 3 && snapshot.total == 3);
	assert(held[0].input_pitch == 60 && held[1].input_channel == 3);
	assert(!held[2].emitted);
	snapshot = monitor.copy_held(ledger, held, 1);
	assert(snapshot.count == 1 && snapshot.total == 3);
	snapshot = monitor.copy_held(ledger, nullptr, 0);
	assert(snapshot.count == 0 && snapshot.total == 3);

	monitor.set_frozen(true);
	monitor.record(note(0, 1, 70));
	monitor.copy_history(history);
	assert(history.frozen && history.events[31].input_pitch == 34);
	MIDIConnectionNoteState::entry_t released;
	assert(ledger.take(0, 1, 60, 1, released));
	snapshot = monitor.copy_held(ledger, held, 3);
	assert(snapshot.count == 2 && held[0].input_pitch == 62);
	monitor.clear();
	monitor.copy_history(history);
	assert(history.count == 0 && history.overwritten == 0 && history.frozen);
	assert(ledger.count() == 3);

	MIDINoteTrace serial;
	serial.configure(1, 1);
	MIDINoteTraceContext context(&serial, note(0, 1, 72), &monitor);
	monitor.set_frozen(false);
	context.record(MIDINoteTraceKind::SEND_ON, 73, 2, 1, 100);
	monitor.copy_history(history);
	assert(history.count == 1 && history.events[0].output_pitch == 73);
	assert(serial.count() == 0 && serial.source_filter == 1);
	context.event = note(1, 1, 80);
	context.record(MIDINoteTraceKind::SEND_ON, 81, 1, 1, 101);
	assert(serial.count() == 1);
	monitor.clear();
	context.event = note(0, 1, 60);
	context.event.output_pitch = 62;
	context.event.quantise = 2;
	context.record(MIDINoteTraceKind::SEND_ON, 62, 2, 1, 102);
	context.record_target(MIDINoteTraceKind::TARGET_ON, 62, 74, 75, 2, 103);
	monitor.copy_history(history);
	assert(history.count == 2);
	assert(history.events[1].kind == MIDINoteTraceKind::TARGET_ON);
	assert(history.events[1].input_pitch == 60);
	assert(history.events[1].output_pitch == 62);
	assert(history.events[1].target_input_pitch == 62);
	assert(history.events[1].range_pitch == 74 && history.events[1].target_pitch == 75);
	assert(history.events[1].output_channel == 2 && history.events[1].quantise == 2);
	context.record_target(MIDINoteTraceKind::TARGET_RANGE_DROP, 62, -1, -1, 2, 104);
	context.record_target(MIDINoteTraceKind::TARGET_TUNING_DROP, 62, 127, -128, 2, 105);
	monitor.copy_history(history);
	assert(history.events[2].kind == MIDINoteTraceKind::TARGET_RANGE_DROP);
	assert(history.events[2].range_pitch == -1);
	assert(history.events[3].kind == MIDINoteTraceKind::TARGET_TUNING_DROP);
	assert(history.events[3].range_pitch == 127 && history.events[3].target_pitch == -128);
	assert(serial.count() == 1);
	monitor.clear();
	assert(serial.count() == 1 && serial.enabled);

	MIDINoteTraceContext ui_only(nullptr, note(0, 1, 60), &monitor);
	ui_only.record(MIDINoteTraceKind::SEND_OFF, 61, 2, 0, 102);
	monitor.copy_history(history);
	assert(history.count == 1 && history.events[0].kind == MIDINoteTraceKind::SEND_OFF);
	MIDINoteTraceContext *slot = nullptr;
	{
		MIDINoteTraceScope outer(slot, &context);
		{
			MIDINoteTraceScope inner(slot, &ui_only);
			assert(slot == &ui_only);
		}
		assert(slot == &context);
	}
	assert(slot == nullptr);

	monitor.close();
	monitor.record(note(0, 1, 65));
	monitor.copy_history(history);
	assert(history.count == 1);
	assert(monitor.copy_held(ledger, held, 3).count == 0);
	monitor.open(1, 1);
	monitor.copy_history(history);
	assert(history.count == 0 && !history.frozen);
	assert(monitor.copy_held(ledger, held, 3).count == 1);
	monitor.open(-1, 1);
	assert(!monitor.accepts(-1, 1));
	assert(monitor.copy_held(ledger, held, 3).count == 0);

	MIDIConnectionNoteState full;
	for (int pitch = 0; pitch < 128; ++pitch)
		assert(full.record(0, 1, pitch, 1, pitch, 1, 100, true));
	monitor.open(0, 1);
	MIDIConnectionNoteState::entry_t all_held[128];
	snapshot = monitor.copy_held(full, all_held, 128);
	assert(snapshot.count == 128 && snapshot.total == 128);
	assert(all_held[127].output_pitch == 127);
	monitor.record(note(0, 1, 60));
	auto dispatch = note(0, 1, 60);
	dispatch.kind = MIDINoteTraceKind::DISPATCH_ON;
	monitor.record(dispatch);
	monitor.copy_history(history);
	assert(history.count == 1);
}
