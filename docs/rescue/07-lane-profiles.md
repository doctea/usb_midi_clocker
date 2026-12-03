# Lane profiles (draft)

What each lane-compatible behaviour means for **mute**, **lock**, **clips** and the **device knobs**. This is drafted from the code; please edit freely. Each section ends with a **You:** line.

These feed v1 steps 3 (lock), 4 (mute), 5 (clips) and 7 (device knobs). Lanes themselves (step 2) don't depend on any of this.

---

## Rules for choosing device-knob controls (proposed)

1. **Fun to play live comes first.** Page 1 is the page you'd reach for mid-jam.
2. **Leave out settings that are risky mid-set:** output routing, MIDI channels, anything that can leave notes hanging.
3. **Edit base values, not modulation.** The knobs change the setting itself. Modulation still applies on top (as in the direct-controls work).
4. **Up to 8 controls per page.** Group them by meaning (e.g. "the 4 densities"), not by where they happen to sit in the code.
5. **On/off and list settings on a knob:** the knob sweeps through the options (off/on = left/right half). Or, later, use one of the device buttons for on/off.
6. **Every page has a short name**, shown in the flash message when you switch to it.

**You:**

---

## EucDrums (Euclidian Rhythms): generator

- **Mute:** pause its outgoing connections (drum triggers, envelopes…).
- **Lock:** all patterns plus the sequencer seed (so no mutation). Your idea: also per-**density group** locks later.
- **A clip keeps:** each pattern's steps, pulses, rotation, duration and tie, the density-group amounts, mutation settings and seed. *Not* output routing.
- **Device knobs, page 1 ("Groups"):** the 4 density amounts, mutation amount, and 3 spare (seed? shuffle amounts?).
- **Later pages:** one per pair of patterns (steps / pulses / rotation / duration). The direct-controls work already does this.

**You:**

## FlexiArp: generator

Its patterns (4 Euclidean) *and* its outputs (the notes they play).

- **Mute:** pause its outgoing connections.
- **Lock:** its patterns plus its seed, like EucDrums.
- **A clip keeps:** pattern settings plus the output settings (base degree, change, direction, reset, modulation…).
- **Device knobs, page 1:** to decide. Perhaps one knob per output for "base degree" or "change", plus the 4 pattern densities.
- **Later pages:** one per output (its 5 or so settings), and one for the patterns.

**You:**

## Turing Machine: generator

- **Mute:** pause its outgoing connections.
- **Lock:** whole pattern lock (no more changes). Per-step mutation locks already exist too.
- **A clip keeps:** the played notes (`events`), mutation locks, probability, steps, duration.
- **Device knobs, page 1:** probability (the classic Turing knob), steps and duration, for each pattern that fits.
- **To check:** how many Turing patterns are in use, and whether one page covers them.

**You:**

## Progression (chords): generator

- **Mute:** pause its outgoing connections (chord, bass and top-note outputs).
- **Lock:** nothing yet. Your idea of mutating chord progressions that can be locked would fit here later.
- **A clip keeps:** the chord, bass and top-line octaves. **Scenes**, not clips, change the chord progression itself.
- **Device knobs, page 1:** chord / bass / top-line octave, plus maybe the "harmony walking" settings.
- **To check:** which harmony settings are safe to turn live.

**You:**

## Skulpt: destination

- **Mute:** pause its *incoming* connections.
- **Lock:** nothing.
- **A clip keeps:** its synth parameter values (a "patch").
- **Device knobs, page 1 ("Tone"):** filter cutoff, filter reso, osc mix, osc morph, FM amount, distortion, glide, spread.
- **Page 2 ("Delay/Mod"):** delay time, delay feedback, delay dry/wet, ring mod, velocity depth, aftertouch depth.
- **Leave out:** voice mode, chord mode, oscillator wave choices (jumpy changes), sustain pedal.
- **Note:** these are MIDI CC Parameters. The knobs would edit their base value; to check that this works the same way as for Euclidean settings.

**You:**

## Neutron: destination (the simple first test)

- **Mute:** pause its *incoming* connections.
- **Lock:** nothing.
- **A clip keeps:** NoteLimit, drone and machinegun settings.
- **Device knobs, page 1:** lowest note, highest note, lowest-note mode (drop/wrap), highest-note mode (drop/wrap), drone (off/on), machinegun (rate).
- **To check:** what machinegun's values mean (off, plus a rate?).

**You:**
