#include <assert.h>
#include <iostream>

#include "midi/midi_held_harmony.h"

int main() {
	MIDIHeldHarmony harmony;
	assert(!harmony.is_active());

	// C, F# and Bb: not in any one major key
	harmony.note_on(48, 100);
	harmony.note_on(54, 105);
	harmony.note_on(70, 110);
	assert(harmony.is_active());
	assert(harmony.snap(61) == 60);
	assert(harmony.snap(65) == 66);
	assert(harmony.snap(69) == 70);
	assert(harmony.snap(63) == 66);		// halfway goes up
	assert(harmony.snap(0) == 0 && harmony.snap(127) == 126);

	// sounding notes move once, after the chord settles
	assert(!harmony.take_settled_change(129));
	assert(harmony.take_settled_change(130));
	assert(!harmony.take_settled_change(200));

	// the same note in two octaves stays until both are released
	harmony.note_on(60, 300);
	harmony.note_off(48, 310);
	assert(harmony.snap(61) == 60);
	assert(!harmony.take_settled_change(400));

	// playing the same chord again quickly isn't a change
	harmony.clear(500);
	assert(!harmony.is_active());
	harmony.note_on(60, 505);
	harmony.note_on(66, 505);
	harmony.note_on(70, 505);
	assert(!harmony.take_settled_change(600));

	harmony.clear(700);
	assert(harmony.take_settled_change(720));

	harmony.note_on(-1, 800);
	harmony.note_off(128, 800);
	assert(!harmony.is_active());

	std::cout << "Held harmony tests passed\n";
}
