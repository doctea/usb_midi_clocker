# Direct controls

Direct controls let hardware controllers (and later Session) read and edit an
object's plain settings, such as a Euclidean pattern's steps, through the same
path the menu uses. They are separate from Parameters: no modulation, just the
saved base value.

## Layers

| Layer | Where | Job |
|---|---|---|
| Model | `foundling/include/direct_controls.h` | `DirectControlHost` lists its controls; each `DirectControl` reads, validates, writes and formats one value. No UI or hardware dependencies. |
| Hosts | e.g. `seqlib/.../Euclidian/Pattern.h` | `EuclidianPattern` exposes steps, pulses, rotation and duration. Its menu builds its widgets from the same controls. |
| Mapper | e.g. `include/behaviours/behaviour_apc40mkii.h` | Decides which physical control edits which `DirectControl`, converts hardware values, and drives LED feedback. Session will become a mapper. |
| Feedback | `mymenu/include/menu_direct_control_feedback.h` | Turns reported changes and mappings into flash messages. |

The model never knows who changed a value, so menu edits, mutation and project
loads don't trigger controller messages. Only the mapper reports changes.

## APC40 device knobs (opt-in)

Build with `-DENABLE_APC40_EUCLIDEAN_DEVICE_KNOBS` (needs `ENABLE_SESSION`).
The 64 device knobs then stop being modulation sources, so saved modulation
slots that used them come back empty.

- The device knobs follow the **selected Session lane**. Device bank button N
  shows knob page N of that lane's behaviour (`get_lane_knob_page()`, see
  `include/session/lane_knobs.h`). Knobs with nothing mapped have their ring
  turned off.
- EucDrums: page 1 "Groups" = density groups 1-4 / master density, mutation
  amount, shuffle 1 and 2; then two patterns per page (steps, pulses,
  rotation, duration), 14 patterns in all.
- Master density is seqlib's multiplier over all four groups, so their
  proportions are kept. Centre = groups as set (x1), fully left = x0, fully
  right = x1.5. Its ring lights from the centre. The four density knobs show
  and set **what you hear** (group x master), so their rings move when master
  turns. Turning one stores knob / master; past the top the ring shows full.
  At x0 nothing is heard, so the density knobs show and set the stored values
  (set the groups up silently, then bring master in).
- **Held knobs:** when a knob's turns are kept but not heard (lane frozen, or
  master at x0), its ring is a single dot instead of a bar, and its flash says
  why, e.g. `Density 1 0.60 (master x0)`. A knob says whether freezing holds it
  (`LaneKnob::frozen_with_lane`; the shuffle knobs don't), and can give its own
  reason through `LaneKnob::hold_source`.
- Shuffle 1 and 2 are centred (-1..1, no shuffle in the middle).
- **Detents:** a few knob positions (6 of 128) around a detent all land
  exactly on its value, like a pan pot's centre click. On the Groups page:
  master at x1, each density at "as written" (0.67), and shuffle at 0.
  Add one with `LaneKnob::add_detent(value)` (up to 2 per knob; ignored on
  controls with fewer than 16 steps). The maths is in
  `include/session/knob_mapping.h`, tested by `test/native/knob_mapping_test.cpp`.
- Parameters go on a page through `ParameterKnob` (edits the base value) or
  `ScaledParameterKnob` (shows and sets base x a factor), both in
  `include/session/parameter_knob.h`.
- Page layout labels are cut to 5 characters so two rows of four fit in a
  readable font.
- Rings follow the model. A ring is only rewritten when its position no longer
  maps to the current value, so turning a knob is never fought.
- Knob writes happen inside the atomic `do_reads()` block; feedback messages
  and ring updates are done from the behaviour's `loop()`.
- Turning a knob flashes e.g. `Kick: Steps 12` with a range bar. Centred knobs
  get a bar that fills from the middle, like their ring. Selecting a
  lane or page flashes the page layout, e.g. `Lane 1: Groups (1/8)` over the
  labels in two rows of four, even if it was already selected (press it again
  as a reminder). Flash boxes need `ENABLE_MENU_FLASH=1`.

## Adding a host

1. Inherit `DirectControlHost` (non-virtually) and implement
   `get_direct_control_count()`, `get_direct_control()` and, ideally,
   `get_direct_control_host_label()`.
2. Subclass `TypedDirectControl<YourHost, Value>` per kind of value. Keep the
   instances as function-local statics; one instance serves every host.
3. Do any side effects (marking dirty, syncing working copies) in `set_value()`.
   Override `maximum_value()` etc. for ranges that depend on the host or time
   signature, and `format_value()` for units.
4. Use the same controls for the host's menu widgets so there is one write path.

`EuclidianArgumentControl` and `EuclidianDurationControl` are the reference
example.

## Not yet done

- Child hosts (a Behaviour exposing its sequencer's and patterns' controls).
- Knob pages for FlexiArp, Turing, Skulpt, Neutron and Progression (v1 step 7b).
- Float, enum and action controls in practice; the model supports floats.
- Menu widgets still fix their range when created, so a live maximum is not
  reflected in the menu.

## Tests

| Command | Covers |
|---|---|
| `python3 ../my_libraries/foundling/test/direct_controls_host_test.py` | Model contract: types, validation, formatting, lookup |
| `python3 ../my_libraries/seqlib/test/direct_controls_host_test.py` | Real `EuclidianPattern`: base edits, mutation, locks, live ranges |
| `node ../my_libraries/mymenu/test/direct_control_feedback_host_test.js` | Flash message text, replacement keys, range bar, mapping summary |
| APC40 library native tests (`tests/apc40_tests.cpp`) | Device knob and bank-selection callbacks |
| `test/native/knob_mapping_test.cpp` (see `test/README`) | Knob positions <-> values, detents |
