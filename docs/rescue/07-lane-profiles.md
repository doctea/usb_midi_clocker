# Lane profiles (draft)

What each lane-compatible behaviour means for **mute**, **lock**, **clips** and the **device knobs**. This is drafted from the code; please edit freely. Each section ends with a **You:** line.

These feed v1 steps 3 (lock), 4 (mute), 5 (clips) and 7 (device knobs). Lanes themselves (step 2) don't depend on any of this.

---

## Summary of your answers (2026-12-04)

**For v1, at the step named:**
- **Step 7, device-knob pages:**
  - Pages can mix **direct controls** and **Parameter base values**. Some settings only exist as Parameters, so a page needs both. (Likely approach: a small adapter that presents a Parameter as a direct control.)
  - Switching page or lane **flashes the page name plus all 8 controls, laid out like the knobs** (2 rows of 4).
  - On/off and list settings sweep across the knob.
- **First pages:**

  | Lane | Top row | Bottom row |
  |---|---|---|
  | **EucDrums** | 4 density groups | master density · mutation amount · shuffle 1 · shuffle 2 |
  | **FlexiArp** | 4 pattern densities | master density · mutation amount · ? · ? |
  | **Turing** (4 patterns) | probability ×4 | steps ×4 (my suggestion); duration on page 2 |
  | **Skulpt** | "Tone" (8 controls) | page 2 "Delay/Mod", the "jumpy" ones included |
  | **Neutron** | lowest/highest note and their drop/wrap modes | drone on/off, machinegun 0–4 |
  | **Progression** | a few prototype harmony controls, to try out | |

- **Later pages:**
  - EucDrums and FlexiArp: two patterns per page.
  - FlexiArp: one page per output, starting with the most fun settings.
  - Turing: output pages for NoteLimit and octave.

**New things these need:**
- **"Master density" (built):** a multiplier over all 4 density groups, keeping their proportions.
  - Centre = groups as set (x1), fully left = x0, fully right = x1.5 (overdrive).
  - The density knobs show and set **what you hear**, so they move when master turns.
  - At x0 they show and set the stored values instead, so you can set the groups up silently.
  - Below x1 they can't reach full; in overdrive a ring can pin at full.
  - Lives in seqlib's Euclidean sequencer, so FlexiArp has one too.

**Parked (not v1):** they're now in the vision doc.
- **Only 2 shuffle groups instead of 4.** Today this is the `-DNUMBER_SHUFFLE_PATTERNS=4` build flag. Lowering it is a one-line change, but saved projects may reference groups 3–4, so it needs a quick look first.
- **Device knobs editing modulation slots** (amounts, polarity).
- **Extra jobs for the device buttons** (shift layers).
- **Progression "alt pad mode"** for switching progressions; clips that change progressions.
- **Neutron:** drone for half a bar, a bar or several bars; a modulatable machinegun rate.
- **A running list of anywhere notes can hang**, to fix.

---

## Rules for choosing device-knob controls (proposed)

1. **Fun to play live comes first.** Page 1 is the page you'd reach for mid-jam.
2. **Leave out settings that are risky mid-set:** output routing, MIDI channels, anything that can leave notes hanging.
3. **Edit base values, not modulation.** The knobs change the setting itself. Modulation still applies on top (as in the direct-controls work).
4. **Up to 8 controls per page.** Group them by meaning (e.g. "the 4 densities"), not by where they happen to sit in the code.
5. **On/off and list settings on a knob:** the knob sweeps through the options (off/on = left/right half). Or, later, use one of the device buttons for on/off.
6. **Every page has a short name**, shown in the flash message when you switch to it.

**You:**

2. Ideally, there aren't any ways for us to get hanging notes, and if there are we should add that to a list to fix.  Routing changes are something I think we will tackle in a v2 'routing matrix on pads' feature, so we don't want to put those on the knobs now.
3. The knobs should primarily control parameters that are fun and safe to tweak live, rather than deep configuration settings that could disrupt the session.  Sometimes, settings are only implemented as Parameters, rather than direct controls; so we will probably want to curate some of these things.
3a. We might also want to implement a way to use the device knobs to manipulate modulation slot values (amounts, polarities, etc); but this will require more consideration and careful UI design to avoid confusion during live performance so can be left for a later revision.
4. Agree, they should be grouped into what makes logical and fun playing.
5. On/off and list settings on a knob should be intuitive. The knob sweeps through the options (off/on = left/right half). I don't know if we will be able to 'overload' the device buttons for such things, but it could be a useful way to extend the control surface if we can make it clear to the user. Leave it for consideration for a later revision.
6. Yes, sounds good.  Think the flash message shown when page is changed / lane is switched should indicate the current page and also all its controls, in layout that they are on screen, so the user can quickly see what each knob is for.

---

## EucDrums (Euclidian Rhythms): generator

- **Mute:** pause its outgoing connections (drum triggers, envelopes…).
- **Lock:** all patterns plus the sequencer seed (so no mutation). Your idea: also per-**density group** locks later.
- **A clip keeps:** each pattern's steps, pulses, rotation, duration and tie, the density-group amounts, mutation settings and seed. *Not* output routing.
- **Device knobs, page 1 ("Groups"):** the 4 density amounts, mutation amount, and 3 spare (seed? shuffle amounts?).
- **Later pages:** one per pair of patterns (steps / pulses / rotation / duration). The direct-controls work already does this.

**You:**

Probably a shuffle amount is the most useful one to add to the '3 spare' knobs to start with; and actually, we probably only really need 2 shuffle groups in the whole system, not 4. Maybe also one knob to modulate all 4 density groups simultaneously would be a good addition to the system.
So if the second row of the first page were to be master-density - mutation amount - shuffle amount 1 - shuffle amount 2, then that would fill that page already.

## FlexiArp: generator

Its patterns (4 Euclidean) *and* its outputs (the notes they play).

- **Mute:** pause its outgoing connections.
- **Lock:** its patterns plus its seed, like EucDrums.
- **A clip keeps:** pattern settings plus the output settings (base degree, change, direction, reset, modulation…).
- **Device knobs, page 1:** to decide. Perhaps one knob per output for "base degree" or "change", plus the 4 pattern densities.
- **Later pages:** one per output (its 5 or so settings), and one for the patterns.

**You:**

- Device knobs page 1:
  - Top row: 4 pattern densities.
  - Bottom row: master-density - mutation amount; unsure, unsure
- Later pages:-
  - As with Euclidian, two patterns per page (steps / pulses / rotation / duration); this will use 2 pages in total.
  - Then page for each of the 4 outputs.  The controls available per output are:-
    - Quant to scale or chord
    - NoteLimit low  + policy (drop/wrap)
    - NoteLimit high + policy (drop/wrap)
    - Octave
    - Base degree
    - Change
    - Direction
    - Reset on (none/bar..etc..phrase)
    - Since there are potentially more settings than we have knobs per bank, we might need to consider if there is anything we can do to make this more manageable, such as using shift layers or context-sensitive controls, but just allowing basic or the most fun/obvious options at first is a reasonable starting point.

## Turing Machine: generator

- **Mute:** pause its outgoing connections.
- **Lock:** whole pattern lock (no more changes). Per-step mutation locks already exist too.
- **A clip keeps:** the played notes (`events`), mutation locks, probability, steps, duration.
- **Device knobs, page 1:** probability (the classic Turing knob), steps and duration, for each pattern that fits.
- **To check:** how many Turing patterns are in use, and whether one page covers them.

**You:**

There are 4 turing patterns.  Each has its own probability, steps, and duration settings.  More may follow later.
Each of the 4 outputs each has NoteLimit low and high, with policies for drop/wrap for each, and an octave shift setting.  Whether these Octave settings are redundant with the NoteLimit settings remains to be seen.

## Progression (chords): generator

- **Mute:** pause its outgoing connections (chord, bass and top-note outputs).
- **Lock:** nothing yet. Your idea of mutating chord progressions that can be locked would fit here later.
- **A clip keeps:** the chord, bass and top-line octaves. **Scenes**, not clips, change the chord progression itself.
- **Device knobs, page 1:** chord / bass / top-line octave, plus maybe the "harmony walking" settings.
- **To check:** which harmony settings are safe to turn live.

**You:**

Possiblilities:-
We may make clips able to store or modify progressions later. Remains to be seen. 

Options for controls could be key, scale, harmony walk, chord type, inversion, voicing, and harmonic rhythm; speed of cadence.

NoteLimits could be used to restrict the range of notes for each output, similar to how they are used in the Turing Machine section.

An 'Alt-Pad-Mode' for this would be to allow the user to quickly switch between different chord progressions or harmonic settings using an alternate pad mode, providing more flexibility in live performance or composition.

Undecided final form of this; but I think we could probably add a few prototype controls here that we can manipulate live to shape the harmonic content and progression of the music and we can get a feel from that how useful and fun they will be.

## Skulpt: destination

- **Mute:** pause its *incoming* connections.
- **Lock:** nothing.
- **A clip keeps:** its synth parameter values (a "patch").
- **Device knobs, page 1 ("Tone"):** filter cutoff, filter reso, osc mix, osc morph, FM amount, distortion, glide, spread.
- **Page 2 ("Delay/Mod"):** delay time, delay feedback, delay dry/wet, ring mod, velocity depth, aftertouch depth.
- **Leave out:** voice mode, chord mode, oscillator wave choices (jumpy changes), sustain pedal.
- **Note:** these are MIDI CC Parameters. The knobs would edit their base value; to check that this works the same way as for Euclidean settings.

**You:**

Sounds good.  I think the 'jumpy changes' ones you mention can be added too.  We'll also probably add more of the Skulpt's parameters over time.

## Neutron: destination (the simple first test)

- **Mute:** pause its *incoming* connections.
- **Lock:** nothing.
- **A clip keeps:** NoteLimit, drone and machinegun settings.
- **Device knobs, page 1:** lowest note, highest note, lowest-note mode (drop/wrap), highest-note mode (drop/wrap), drone (off/on), machinegun (rate).
- **To check:** what machinegun's values mean (off, plus a rate?).

**You:**

Yes, machinegun 0 means off. 1 means 'note is reset and replayed on every beat'.  2 means 'note is reset and replayed on every half-beat', and so on for higher values, increasing the frequency of note retriggering, so long as a note is being held.  We only go up to 4 so far.  This allows for rhythmic repetition of held notes, adding a percussive or stuttering effect depending on the rate.

Drone mode (off/on) determines whether held notes are sustained for the duration of the bar.  It automatically resets at the start of each new bar; the first note to be encountered during the bar is then droned.  Droned notes are considered to be 'held' by the machinegun.  When drone mode is off, notes are played normally without automatic sustaining.  May be room for more options for machinegun too.  And/or maybe making the rate modulatable.

There is probably scope here to add more options to Drone, such as changing from per-bar droning to shorter and longer durations. For example, we could introduce a setting to sustain notes for half a bar, a full bar, or multiple bars, giving more control over the texture and rhythmic feel of the droned notes.