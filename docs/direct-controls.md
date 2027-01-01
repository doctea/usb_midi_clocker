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

With `-DENABLE_APC40_LANE_KNOBS`, the device knobs edit the selected
Session lane's direct controls and Parameters, a page at a time. See
[session-knobs.md](session-knobs.md).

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
