# Session device knobs

How the APC40's 8 device knobs work in Session. Build with
`-DENABLE_APC40_LANE_KNOBS` (needs `ENABLE_SESSION`). The underlying "direct
controls" are described in [direct-controls.md](direct-controls.md).

## Pages

- The knobs follow the **selected lane**. Device bank button N shows page N
  of that lane's behaviour.
- Each lane remembers its bank. Selecting a lane brings back the bank it was
  last on, and lights that Bank button. (Not saved with the project: every
  lane starts on bank 1.)
- Selecting a lane or page flashes it: headed `Lane 1: Euclidian Rhythms`,
  then the page in large text, e.g. `Groups (1/8)`, over the 8 labels in two
  rows of four. Pressing the current one again shows it again, as a
  reminder.
- Labels are up to 4 characters, so a row fits the screen in large text.
- Knobs with nothing on them have their ring off.

**EucDrums and FlexiArp** (they share this code, in
`include/behaviours/behaviour_euclidian_base.h`):
- page 1 "Groups": density groups 1–4 / master density, mutation, shuffle 0
  and 1;
- EucDrums: then two patterns per page (steps, pulses, rotation, duration).
- FlexiArp's 4 patterns each have their own density group, so its Den1–4
  are one per pattern.

**FlexiArp** (`include/behaviours/behaviour_flexiarp.h`): after "Groups", one
page per channel, "Pat1 / Out A" to "Pat4 / Out D":
- top row: pattern N's steps, pulses, rotation, duration;
- bottom row: output N's base degree, next mode (Never, Bounce up…),
  change every (0 = never), octave.
- The bottom row is always output N. If pattern N is routed to another
  output, the page name says so, e.g. "Pat2>Out C / Out B".
- The whole page flashes in the pattern's colour.
- Pages 6–8 are free.

**Turing** (`include/behaviours/behaviour_turingmachine.h`), one page per
channel, "TM 1" to "TM 4":
- top row: that pattern's probability, steps, duration, mutation lock
  amount;
- bottom row: that output's note-limit knobs (below), then octave.
- The whole page flashes in the pattern's colour.
- Pages 5–8 are free (e.g. for a combined output later).

**Neutron** (`include/behaviours/behaviour_midibass.h`), one page "Notes":
- top row: the note-limit knobs (below);
- bottom row: Drone (off/on), MGun (off, 1–4 per beat).
- Session shows Neutron's own menu page.

**Skulpt** (`include/behaviours/behaviour_skulptsynth.h`), three pages of its
synth Parameters, so a clip on the lane keeps them as a patch:
- "Tone": Cut, Res, Mix, Mrph / FM, Dist, Glid, Sprd;
- "FX": delay time, feedback and dry/wet, Ring / Velo, Aft, Note (centred),
  delay Sync;
- "Voice": Osc1, Osc2, Voic (voice mode), Chrd (chord mode) / the note-limit
  knobs.
- To add another Parameter, put its label in a free slot in
  `lane_knob_spec()`.

**Progression** (`include/behaviours/behaviour_progression.h`), one page
"Harmony":
- top row: Walk, Root, Mode, Rate.
  - Walk steps through keys and modes, changing as few notes as it can each
    step. Root and Mode set them directly.
  - The key is shared by every lane, not just this one.
  - Rate: a new chord every bar or every phrase.
- bottom row: chord, bass and top-line octave.
- A clip on this lane keeps all of these, so it works as a key change.

## Note-limit knobs

Every page with note limits uses the same three knobs, in this order:
- **Low**, **High**: the lowest and highest note, one step per note. The
  flash shows the note name.
- **Mode**: what happens to notes outside low–high, at each end: drop
  them, or wrap them by octaves. Four positions: both drop, low wraps,
  high wraps, both wrap.

Freezing a lane never holds them.

## Session button: find the page in the menu

- **Session** shows the menu page for what the knobs are editing: the
  selected lane's current bank.
- Press again for the next page of that bank, e.g. Turing's TM 1 pattern
  page, then its output page. After the last one, it goes back to where the
  menu was.
- **Shift + Session** goes straight back.
- Changing bank or lane mid-way keeps the place to go back to.
- Which pages: EucDrums/FlexiArp "Groups" → the page with the densities;
  EucDrums pattern banks → each pattern's page. Turing and FlexiArp → the
  channel's pattern page, then its output page. Other lanes → the behaviour's own page.
- While MIDI Learn is on, Session keeps its old job: choosing whether the
  APC40 takes part.
- Console: `lanes page`, `lanes page back`.

## Turning a knob

- It edits the setting's **base value**. Modulation still applies on top.
- The screen flashes e.g. `Kick: Steps 12`, with a bar.
- The flash is in the pattern's colour for pattern knobs (as in its menu
  pages) and for all of a Turing channel's page, and the lane's colour
  otherwise.
- Rings follow the value, and are only rewritten when they've drifted, so a
  turn is never fought.

## Centred knobs

- Their ring and flash bar fill from the middle.
- Used where the middle means "no change": master density (x1), shuffle (0).

## Held knobs

Sometimes a turn is kept but not heard:
- **the lane is frozen;**
- **master density is at x0.**

The ring then shows a single dot instead of a bar, and the flash says why,
e.g. `Density 1 0.60 (master x0)`.

Shuffle knobs are never held by freeze, because shuffle is shared by the whole
system. Nor are note limits, Turing's octaves, FlexiArp's output knobs, or
Neutron's drone and machinegun.

## Detents

A few knob positions around a special value all land exactly on it, like a
pan pot's centre click.
- master at x1;
- each density at "as written";
- shuffle at 0.

## Master density

- A multiplier over all 4 density groups, keeping their proportions.
  - Centre = as set (x1).
  - Fully left = x0.
  - Fully right = x1.5.
- The density knobs show and set the **effective** value (group × master), so
  their rings move when master turns.
- At x0 nothing is heard, so they show and set the stored values instead. You
  can set the groups up silently, then bring master in.

## Freezing a Turing lane

- The notes stop changing.
- Steps and duration hold the values they had when it froze, modulation
  included. Turns are kept and heard on unfreeze.

## Putting a behaviour on a lane

Override `get_lane_role()` in the behaviour, returning `LaneRole::Generator`
(it makes notes, e.g. Turing) or `LaneRole::Destination` (it plays them, e.g.
Neutron). That's all: it then appears in the lane menus and `lanes
candidates`. Its label is the lane's name everywhere, and its colour is the
lane's colour.

## Adding knob pages to another lane

The simplest example to copy is Neutron, in `behaviour_midibass.h`. Turing
(`behaviour_turingmachine.h`) shows several pages.

1. **Override two functions** in the behaviour, inside
   `#ifdef ENABLE_PARAMETERS`:
   - `get_lane_knob_page_count()`: how many pages (1–8);
   - `get_lane_knob_page(index, page)`: fill `page.name` and up to 8
     `page.knobs[]`. Knobs 0–3 are the top row, 4–7 the bottom row.
2. **Make the knobs on first use**, not in the constructor, because the
   Parameters don't exist yet then. Keep them as members, built once.
3. **Pick the knob type:**
   - a Parameter → `ParameterKnob` (find it with `find_parameter()`; use
     `whole_number_step()` for whole-number values);
   - a plain getter/setter (no Parameter) → `FunctionKnob`, with a formatter
     for named values like "off"/"on";
   - note limits → `NoteLimitKnobs`: `build()` once, then `place()` puts
     Low · High · Mode into three slots. Always use this, so note limits
     look the same everywhere.
4. **Short labels:** 4 characters at most, so a row fits the screen.
5. **Per knob, if needed:** `centred`, `add_detent()`,
   `frozen_with_lane = false` (for settings freeze shouldn't hold),
   `set_colour()`.
6. **Optional:** override `get_lane_knob_menu_pages()` (under
   `ENABLE_SCREEN`) so the Session button finds the matching menu pages.
   Without it, Session shows the behaviour's own page.
7. **Docs:** add the lane's layout to the list at the top of this file.

Nothing else needs changing: the APC40, the flashes and the per-lane banks
pick the pages up automatically.

## For developers

| What | Where |
|---|---|
| A page: 8 `LaneKnob`s and a name | `include/session/lane_knobs.h` |
| A behaviour's pages | `get_lane_knob_page_count()` / `get_lane_knob_page()` in `behaviour_base.h`; EucDrums and FlexiArp in `behaviour_euclidian_base.h`; Turing in `behaviour_turingmachine.h`; Neutron in `behaviour_midibass.h`; Skulpt (table-driven) in `behaviour_skulptsynth.h`; Progression in `behaviour_progression.h` |
| Note-limit knobs | `NoteLimitKnobs` (`build()`, then `place()` into 3 slots) in `include/session/note_limit_knobs.h`. Use it for any page with note limits. The Mode knob is in `include/session/note_limit_modes.h`, tested by `test/native/note_limit_modes_test.cpp` |
| Parameters on a page | `ParameterKnob`, `ScaledParameterKnob`, `find_parameter()`, `whole_number_step()`, shuffle helpers in `include/session/parameter_knob.h` |
| Settings with no Parameter | `FunctionKnob` (getter, setter, range) in `include/session/function_knob.h`, tested by `test/native/function_knob_test.cpp` |
| Detent maths | `include/session/knob_mapping.h`, tested by `test/native/knob_mapping_test.cpp` |
| APC40 side | `include/behaviours/behaviour_apc40mkii.h` |
| Session button pages | a behaviour's `get_lane_knob_menu_pages()` (`behaviour_base.h`); the press rules in `include/session/menu_page_cycle.h`, tested by `test/native/menu_page_cycle_test.cpp`; the menu side in `session_loop()` |

Per knob:
- `add_detent(value)` adds a detent. Up to 2 per knob; ignored on controls
  with fewer than 16 steps.
- Pass `true` to the `LaneKnob` constructor for a centred knob.
- `frozen_with_lane = false` stops freeze from holding it.
- `hold_source` gives a knob its own reason to be held, e.g. "master x0".

**Timing:** knob writes happen inside the atomic `do_reads()` block. Flashes
and ring updates are done from the behaviour's `loop()`.

**Note:** with lane knobs on, the 64 device knobs stop being modulation
sources, so saved modulation slots that used them come back empty.
