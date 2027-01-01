#pragma once

#include <stdint.h>

#include "harmony.h"

// The notes held on the matrix's "Harmony" target. While there are any, other routes snap to them
// (see MIDIMatrixManager::follows_held_harmony()).
//
// Notes can arrive in USB or clock callbacks, so this only records them. A change applies to new notes
// straight away; notes that are already sounding are moved from the main loop, by
// MIDIMatrixManager::update_held_harmony().
class MIDIHeldHarmony {
	public:
		// How long the notes must stay the same before sounding notes are moved, so that rolling or
		// changing a chord moves them once.
		static const uint32_t SETTLE_MS = 20;

		void note_on(int pitch, uint32_t now) {
			if (pitch < 0 || pitch > 127)
				return;
			held[pitch / 32] |= (uint32_t)1 << (pitch % 32);
			update_tones(now);
		}
		void note_off(int pitch, uint32_t now) {
			if (pitch < 0 || pitch > 127)
				return;
			held[pitch / 32] &= ~((uint32_t)1 << (pitch % 32));
			update_tones(now);
		}
		void clear(uint32_t now) {
			for (uint32_t &bits : held)
				bits = 0;
			update_tones(now);
		}

		bool is_active() const {
			return !tones.empty();
		}
		pitch_set_t get_tones() const {
			return tones;
		}
		// The nearest held note, in any octave.
		int8_t snap(int8_t pitch) const {
			return snap_pitch(pitch, tones, snap_t::NEAREST);
		}

		// True once after each settled change.
		bool take_settled_change(uint32_t now) {
			if (tones.bits == settled_tones.bits)
				return false;
			if (now - changed_ms < SETTLE_MS)
				return false;
			settled_tones = tones;
			return true;
		}

	private:
		uint32_t held[4] = {};
		pitch_set_t tones;
		pitch_set_t settled_tones;
		uint32_t changed_ms = 0;

		void update_tones(uint32_t now) {
			pitch_set_t updated;
			for (int pitch = 0; pitch < 128; ++pitch) {
				if ((held[pitch / 32] >> (pitch % 32)) & 1)
					updated.add(pitch);
			}
			if (updated.bits == tones.bits)
				return;
			tones = updated;
			changed_ms = now;
		}
};
