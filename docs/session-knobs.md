# Session device knobs

How the APC40's 8 device knobs work in Session. Build with
`-DENABLE_APC40_LANE_KNOBS` (needs `ENABLE_SESSION`). The underlying "direct
controls" are described in [direct-controls.md](direct-controls.md).

## Pages

- The knobs follow the **selected lane**. Device bank button N shows page N
  of that lane's behaviour.
- Selecting a lane or page flashes its layout, e.g. `Lane 1: Groups (1/8)`
  over the 8 labels in two rows of four. Pressing the current one again
  shows it again, as a reminder.
- Labels are cut to 5 characters so they fit.
- Knobs with nothing on them have their ring off.

**EucDrums and FlexiArp** (they share this code, in
`include/behaviours/behaviour_euclidian_base.h`):
- page 1 "Groups": density groups 1–4 / master density, mutation, shuffle 0
  and 1;
- then two patterns per page (steps, pulses, rotation, duration).
- FlexiArp's 4 patterns each have their own density group, so its Dens1–4
  are one per pattern.

## Turning a knob

- It edits the setting's **base value**. Modulation still applies on top.
- The screen flashes e.g. `Kick: Steps 12`, with a bar.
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
system.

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
- The density knobs show and set **what you hear** (group × master), so their
  rings move when master turns.
- At x0 nothing is heard, so they show and set the stored values instead. You
  can set the groups up silently, then bring master in.

## For developers

| What | Where |
|---|---|
| A page: 8 `LaneKnob`s and a name | `include/session/lane_knobs.h` |
| A behaviour's pages | `get_lane_knob_page_count()` / `get_lane_knob_page()` in `behaviour_base.h`; EucDrums and FlexiArp in `behaviour_euclidian_base.h` |
| Parameters on a page | `ParameterKnob`, `ScaledParameterKnob`, `find_parameter()` in `include/session/parameter_knob.h` |
| Detent maths | `include/session/knob_mapping.h`, tested by `test/native/knob_mapping_test.cpp` |
| APC40 side | `include/behaviours/behaviour_apc40mkii.h` |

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
