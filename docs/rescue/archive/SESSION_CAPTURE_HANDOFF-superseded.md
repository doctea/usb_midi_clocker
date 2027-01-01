NOTE: this was produced by a lesser LLM to try and describe some of the mess it got into with the Session implementation. It has been superseded and is only here in case it provides context or ideas that were lost in more recent attempts.





# Nexus6 APC40 Session and Clip Capture Handoff

## Original intent

Session was not conceived as a second save/load system or as a way to copy the complete state of Nexus6. It was conceived as a **live performance layer for changing only the parts of the instrument that the performer has deliberately assigned to a lane**.

The original creative problem was: a Nexus6 pattern/behaviour can be manipulated in many ways, but switching between several prepared variations usually requires direct menu navigation or manual changes to multiple parameters. Session is meant to let the performer:

- prepare a known starting state;
- make one or more visible, audible variations;
- capture those variations while the clock is running or paused;
- trigger the variations by pads or track controls; and
- return to the known state without disturbing unrelated settings.

The central mental model is **lane as a performable target, clip as a partial state change**:

```text
Known baseline
    + live tweak A  -> Clip A
    + live tweak B  -> Clip B

Lane target <- Launch Clip A
Lane target <- Launch Clip B
Lane target <- Stop Lane -> baseline
```

A lane should feel like an instrument channel, even though it does not contain a mixer or copy a complete device. A clip should feel like a preset or Scene, even though it only stores values that changed relative to the baseline. This distinction is important: Session is intended to be selective, fast, reversible, and composable.

The strongest original use case is a Euclidean or Turing pattern whose pulses, rotation, duration, output, tie, probability, mutation, or related settings are adjusted live and captured as variations. The initial hardware target is the APC40 MkII: the 8 track/clip columns naturally map to 8 lanes, the 10 Scene rows map to 10 Scene positions, and Track Select/clip pads/transport controls provide hands-on operation without repeatedly opening menus.

## Why this feature exists

The feature exists to close the gap between editing and performing:

1. **Editing is flexible but slow.** The TFT/menu can expose deep target settings.
2. **Project/scene loading is broad.** It restores a large persistent state and is not focused on a live lane variation.
3. **Snapshots are too coarse for the intended workflow.** The performer should not have to load or copy the whole project to change a pattern lane.
4. **Manual parameter changes are fragile live.** Returning one setting to baseline is easy; returning several coordinated settings is not.
5. **Multiple lanes need independent performance control.** One pattern variation should not reset another lane or the clock.

Session is intended to make a small performance arrangement from live variations: lane assignment, baseline, clips, launch, stop, Solo/Mute, and later quantization.

## What success looks like

The implementation is successful when a user can perform this loop repeatedly:

1. Assign a pattern or behaviour lane.
2. Stop all active clips and accept a baseline.
3. Change several values in that target.
4. Capture them into Clip A.
5. Restore the baseline manually or through Stop Lane.
6. Change a different combination of values.
7. Capture them into Clip B.
8. Launch A and then B while the clock continues.
9. Verify that switching A to B applies both clips' coordinated changes and restores keys that leave the target.
10. Stop the lane and verify that the lane reaches the accepted baseline.
11. Repeat without menu navigation by using the APC40 surface.

Success is not merely a clip cell being marked `C`, a host test passing, or the serial status changing. Success requires observable behavior: several real settings change at capture, those same values recall correctly, unrelated settings remain unchanged, and baseline restoration is predictable.

## Core goals

- Make live variation capture practical during playback and while paused.
- Keep captures lane-local and selective rather than project-global.
- Let the user prepare and recall coordinated changes rather than only one parameter.
- Support independent lanes and independent active clips.
- Keep lane stop and clip switching reversible and understandable.
- Preserve current live settings outside the lane or clip transition unless those settings are deliberately owned by the lane.
- Provide APC40 control and feedback so the workflow is usable away from the TFT menu.
- Keep TFT, serial, and APC operations connected to the same state model.
- Keep Session state RAM-only until the capture/recall model is proven; persistence is secondary.

## Explicit non-goals of the current prototype

- It is not a complete project/file format for lanes or clips.
- It is not a full DAW-style arranger or automation recorder.
- It is not intended to snapshot the entire Nexus6 project into each lane.
- It is not intended to record every parameter movement continuously.
- It does not need to replace existing scene/snapshot/project save/load behavior.
- It should not hide the distinction between baseline, live state, and active clip state.
- It should not make APC or TFT code independently implement capture and recall rules.

## Primary unresolved questions

The one-setting symptom means the feature is not yet considered complete. The next investigation must answer these product and technical questions:

- What is a captured clip supposed to contain when the user changes several real settings, and where can that count be observed directly?
- Is the user baseline the state expected before every clip capture, or are clips captured against some other live reference?
- Which saveable settings are truly eligible for capture and recall in the first useful workflow?
- What should happen if a setting changes while a capture is sampled in the foreground?
- What should happen after project or Scene load?
- What is the exact meaning of Stop Lane when some of an outgoing clip's keys differ from baseline?
- Which lane mode should suppress playback, and how should Solo and Mute interact with clip launch?
- Which hardware actions should be immediate versus quantized?

These questions must be answered with the real saveable targets and observed hardware behavior, not by host tests alone.

## Status correction

The hardware symptom is not yet resolved. The fact that only one setting is visible in a captured clip means there is still no verified explanation that should be treated as fixed.

The previous scope change from `SL_SCOPE_SCENE | SL_SCOPE_SNAPSHOT` to `SL_SCOPE_SCENE | SL_SCOPE_PROJECT | SL_SCOPE_SNAPSHOT` is plausible, but it has not been shown to solve the real Euclidean or Turing-machine clip behavior on hardware. It should not be presented as a fix until the capture is inspected while several values change, the baseline is accepted in the exact firmware build, and the clip entry count is observed.

Several earlier reports were based on host tests and source inspection rather than hardware verification. The test suites catch useful invariants, but they do not verify that real pattern hosts register the values we expect or that a real APC surface shows the feedback described by the protocol.

## Purpose and intended use

Session is intended as a performance tool for moving groups of pattern or behaviour settings through a few prepared states without turning the arranger, project, or full scene system into a live-performance launcher.

It should let an operator prepare eight independent lanes, each containing one saveable Nexus6 target, and trigger Scene-like clips against those lanes while a project or pattern is running. The important use cases are:

- Build variations of one Euclidean or Turing pattern by changing several pattern values, then capture each variation into a clip.
- Switch variations during playback rather than manually changing one parameter at a time.
- Use a clip to make a repeatable performance preset while leaving settings outside that target untouched.
- Keep baseline/rest state explicit, so stopping a lane is predictable and does not reset unrelated parts of the instrument.
- Use lanes independently: a pattern lane can change while other lanes keep their current clip or live state.
- Operate the workflow without a menu on APC40, using Track Select, clip pads, Solo, Activator, Clip Stop, Record, transport controls, and native LED feedback.
- Inspect and override state from the TFT menu or serial console while developing and debugging.

Session is not intended to be a generic snapshot browser, a replacement for project/scene save/load, or a clone of one complete set of machine state into every clip. A lane owns a target subtree; a clip owns only the eligible changes made relative to that lane's baseline. This is meant to keep clips small and composable.

The expected live-performance shape is:

1. Assign patterns or behaviours to lanes.
2. Accept a known baseline for each lane.
3. Tweak several settings live.
4. Capture that live state as a clip.
5. Restore or repeat the baseline, make another variation, and capture it as a second clip.
6. Launch and stop clips on pads or track-strip controls.
7. Optionally Solo or Mute lanes, and use quantize to delay the next clip action.

The prototypes should support both paused and playing operation. Capturing while playing means the user can record live performance edits. Launching and stopping while playing means clips become on-the-fly variations rather than a separate edit mode.

## Task goals

The intended Session workflow is:

1. Assign a saveable Nexus6 target to one of eight lanes.
2. Accept a baseline snapshot for the lane.
3. Change multiple live settings in the assigned target.
4. Capture the changed settings into a Scene/lane clip.
5. Switch clips and return only the keys owned by that clip while leaving unrelated settings alone.
6. Stop a lane and restore it to the accepted baseline.
7. Provide APC40 pads and track controls for live launch, stop, lane selection, capture, and feedback.
8. Keep Session state RAM-only for now. Persistence is a later task.

A clip is deliberately a diff, not a copy of the target or project. Its entries are qualified setting paths with live values at capture time.

## User flow

### Assign and baseline

1. Open the Behaviours target menu and learn a lane assignment.
2. APC Track Select selects the lane after lane learn is armed.
3. On the Session page, assign or select the lane.
4. Choose **Accept Lane Baseline** while no clips are active.
5. The baseline samples every eligible setting under the lane target in capture scope.

The baseline action is lane-specific. It does not run in isolation for all lanes unless `accept_baseline()` is called, normally after a project/scene load.

### Capture

1. Move focus to a Scene and lane.
2. Change multiple settings under the lane target.
3. Choose **Capture** from the menu or press APC Record while on the Session tab.
4. The controller queues capture. Foreground code later samples the live target and diffed snapshot.
5. If no setting changed, the result is `NoChanges`.
6. If the target changed assignment or baseline became stale, capture is `Stale`.

For APC hardware, Record only requests capture when the Session page is open and no lane learn or MIDI learn is active.

### Recall

1. Select a captured pad or call **Launch Clip**.
2. The controller prepares a transition containing:
   - the accepted baseline;
   - the outgoing active clip, if any;
   - the incoming requested clip.
3. If strict application succeeds, the target is changed and the lane active Scene is updated.
4. Stop Lane restores the target toward the accepted baseline.

## Design decisions

### Eight lanes and ten Scene rows

Eight lanes match the APC40's eight track strips and clip-pad columns. Ten rows/scenes match the arranger's ten song sections. This makes the controller data model directly reflect the hardware and arranger rather than introducing a separate generic scene abstraction.

### Lane ownership of a saveable target

A lane points to one saveable target host, such as a Euclidean behaviour or an individual Turing pattern. The target is a stable settings subtree rather than a parameter-manager concept. This allows capture to be recursively diffed from real saveable setting registrations.

Parent/child target overlap is rejected so one lane cannot capture state owned beneath another lane. This protects against two lanes applying conflicting writes to the same subtree.

### Baseline is lane-specific

Baseline state belongs to a target, while lane readiness is separate. A lane can accept a reference snapshot when no active clip prevents reassignment or recall. The lane target remains valid across its lane assignment; reassignment invalidates or ignores clips owned by the old target.

The baseline is intentionally explicit rather than automatically taking every assignment as a reset point. Assigning a lane after making a tweak must not silently turn that tweak into the baseline. The menu exposes **Accept Lane Baseline** as the moment a lane state becomes the reference.

Project/scene loads clear or invalidate the old reference state and require baseline acceptance again. This was chosen because live clip diffs are only meaningful while the accepted baseline corresponds to the target host's current persistent state.

### Clips are diffs, not full copies

A clip stores only settings that differ between the live target and the accepted baseline. This keeps RAM usage and clip size low and means clips can be launched as partial overlays rather than complete project states.

The tradeoff is that clip recall depends on the baseline and ownership of every setting key. It cannot simply write the entire target. The transition code must know:

- the accepted baseline;
- keys owned by the outgoing clip;
- keys owned by the incoming clip.

This also means clips can compose with settings changed outside the clip. If a key is not in the outgoing or incoming clip, recall leaves it alone.

### Scene, project, and snapshot scopes

Capture includes scene, project, and snapshot save scopes. This was intended to cover performance and project-style pattern fields together, including Euclidean pulses, rotation, duration, tie, Turing duration/probability, and array/snapshot state.

The broad scope is not a claim that every setting in those scopes is safe to capture. The eligibility filter is separate, and `locked` is currently excluded explicitly. The intended longer-term design is for saveable settings to carry a capture/recall eligibility or recall strategy.

### Transactional recall

Clip recall prepares the complete outgoing/incoming transition and uses strict application. A failed memory allocation, stale lane state, unknown key, or recall-disabled setting must leave the lane from being half-applied.

Stop Lane restores outgoing clip keys toward baseline instead of resetting the whole lane target. This preserves settings that are unrelated to Session and makes stop symmetric with launch.

### Quantize is a lane action policy

Quantize state is app-owned and not a property of APC protocol translation. The controller queues recall requests rather than immediately writing settings. The APC behavior is responsible for deciding whether an action is eligible and whether it should be called immediately or left pending; the controller owns the queued state and bar/beat timing policy.

Quantize supports none, eight, four, two, one bar, quarter, eighth, and sixteenth-note modes. The exact hardware implementation remains to be confirmed and tested, and should stay isolated from capture/diff logic.

### Lane modes are performance modifiers

Normal, Solo, and Muted are performance state, distinct from assignment and clip state. A lane can remain assigned and contain clips while temporarily suppressed.

Shift+Solo is used for Mute, preserving one APC track control for both modes. Activator and Clip Stop provide immediate lane launch/stop behavior both on and away from the open Session page.

### APC behavior should be an adapter

APC protocol details and generic feedback primitives belong in `apc40mkii`. Nexus Session policy belongs in `SessionController` and app-facing request functions.

The APC behaviour file should identify hardware gestures and call app-owned operations. It should not become the owner of diff storage, saveable tree traversal, baseline semantics, or persistence rules. This separation is intended to keep the standalone APC library reusable and make hardware mapping replaceable.

Native APC blink states were preferred to host software toggles because tempo-synchronized hardware blinking is more consistent and avoids duplicated foreground timers. RGB target colours should remain presentation metadata that the app assigns to targets and that the APC/TFT adapters translate to their respective representations.

### Capture and recall are foreground work

Hardware callbacks publish requested state only. Tree traversal, memory allocation, snapshot capture, strict recall, and status reporting happen in `service_session()`.

This keeps USB and menu callbacks small and reduces the risk that callback context performs complex tree traversal or state mutation. It also gives the controller a clear busy state and allows stale/busy/resource outcomes to be reported consistently.

### RAM-only prototype scope

Clips and active lane state are intentionally RAM-only in the current implementation. Persistence was deferred so lane assignment, capture semantics, recall transitions, and hardware feedback can be validated independently of flash formats and project serialization.

The design decisions that feed persistence later are:

- target identity should remain a stable ID/path;
- captured clips should serialize diffs, not host pointers;
- baseline compatibility must be checked after load;
- project changes must invalidate or refresh baseline state;
- missing settings and changed setting types need an incompatible-state policy;
- assignment and clip persistence should be separate from lane live state.

### APC versus menu parity

Where practical, APC and TFT/menu operations call the same `SessionController` and `request_*` functions. The goal is one state machine with multiple interfaces, not two implementations of Session behavior.

The menu owns user-facing labels and editing controls. APC owns one-shot gesture translation and surface feedback. Serial commands are diagnostics and control hooks over the same model, not a separate Session model.

## Capture implementation: exact locations

### Request

Menu capture request:

- [src/mymenu/menu_session.cpp](src/mymenu/menu_session.cpp#L339)

The menu calls `request_session_capture(true)`.

Hardware capture request:

- [include/behaviours/behaviour_apc40mkii.h](include/behaviours/behaviour_apc40mkii.h#L868)

The APC Record callback calls `request_session_capture(false)` only when Session owns the page.

The wrapper that validates and reports the request is:

- [src/session_controller.cpp](src/session_controller.cpp#L193)

It calls:

```cpp
session_controller.request_capture(
    session_controller.selected_scene(),
    session_controller.selected_lane(),
    overwrite
);
```

The wrapper only accepts/rejects and prints a message. It does not traverse or snapshot the setting tree.

### Queue and validation

Queue and immediate validation are in:

- [include/session_controller.h](include/session_controller.h#L520)

Important checks:

- The Scene and lane indices are valid.
- No capture or recall is already queued.
- The lane has a target.
- The lane target has a valid baseline.
- The clip cell is unoccupied, or overwrite is explicit.

No live sampling occurs here.

### Foreground execution

The foreground loop is:

- [src/session_controller.cpp](src/session_controller.cpp#L272)

`service_session()` gives recall priority, then calls `session_controller.service_capture()` if capture is pending.

The real capture work is:

- [include/session_controller.h](include/session_controller.h#L537)

That function:

1. Clears `capture_pending_` immediately.
2. Verifies the target has not changed or become stale.
3. Allocates a fresh `SL_SnapshotSet` for the live target.
4. Calls `capture_host()` for the lane target.
5. Calls `replace_with_diff()` against the accepted baseline.
6. Replaces or clears the clip cell based on the result.

This is the primary place to inspect when a clip has only one entry.

### Baseline capture

Lane baseline:

- [include/session_controller.h](include/session_controller.h#L489)

Full baseline:

- [include/session_controller.h](include/session_controller.h#L458)

Both call `SL_SnapshotSet::capture_host()` with:

```cpp
capture_scope
capture_eligible
```

The current scope is:

- [include/session_controller.h](include/session_controller.h#L14)

```cpp
SL_SCOPE_SCENE | SL_SCOPE_PROJECT | SL_SCOPE_SNAPSHOT
```

### Diff and tree traversal

The saveload implementation is:

- [my_libraries/saveloadlib/include/saveloadlib.h](../my_libraries/saveloadlib/include/saveloadlib.h#L718)
- [my_libraries/saveloadlib/include/saveloadlib.h](../my_libraries/saveloadlib/include/saveloadlib.h#L946)

`capture_host()`:

1. Counts eligible entries under the target recursively.
2. Allocates one snapshot block for entries and values.
3. Calls `fill_capture_entries()` recursively through saveable children.

`replace_with_diff()`:

1. Clears the result set.
2. Looks up every live entry in the baseline by owner and setting pointer.
3. Calls `snapshot_values_equal()`.
4. Stores only changed entries.

This means one setting in the clip may correctly mean only one setting differs. It does not automatically mean the implementation ignored other settings.

### Recall and transition

Recall is in:

- [include/session_controller.h](include/session_controller.h#L589)
- [include/session_controller.h](include/session_controller.h#L610)

The transition function uses `replace_with_transition()` in saveloadlib. It must apply every outgoing/incoming setting atomically enough to leave the lane unchanged if strict application fails.

## Confirmed real pattern scope registrations

The Euclidean and Turing targets are registered by:

- [src/session_controller.cpp](src/session_controller.cpp#L98)

Individual pattern hosts are discovered beneath the Euclidean or Turing sequencer. They register saveable settings through the pattern/sequencer setup path.

Confirmed Euclidean project/scene registrations include:

- steps
- global density group
- pulses
- rotation
- duration
- tie-on

For the Euclidean implementation, see:

- [my_libraries/seqlib/include/sequencer/Euclidian/Pattern.h](../my_libraries/seqlib/include/sequencer/Euclidian/Pattern.h#L335)

Confirmed Turing project/scene registrations include:

- duration
- probability
- mutation lock active/count

Snapshot registrations include mutation lock byte arrays and pattern event arrays.

For the Turing implementation, see:

- [my_libraries/seqlib/include/sequencer/TuringMachine/TuringMachinePattern.h](../my_libraries/seqlib/include/sequencer/TuringMachine/TuringMachinePattern.h#L178)

The base pattern registration includes scene/project output and scene length, locked state, and optional shuffle state.

See:

- [my_libraries/seqlib/include/sequencer/Base/Patterns.h](../my_libraries/seqlib/include/sequencer/Base/Patterns.h#L234)

## Why the user symptom is still unresolved

### What may produce one entry correctly

- Only one live setting actually changed after the baseline was accepted.
- The baseline was accepted after the settings were changed.
- The setting that changed is project or scene scoped, but the saveable registration mask does not include a capture scope.
- The setting is labeled `locked` and is deliberately filtered.
- The clip cell was overwritten and the old diff was replaced.
- A setting's `snapshot_values_equal()` implementation reports no change even if the visible UI value changed.
- Multiple values share the same setting or host and capture is finding an owner/path mismatch.
- Capture is being called for the wrong lane or target.

### What cannot be inferred from source alone

- Whether the real firmware registered both the lane host and its pattern settings.
- Whether project scope was included in the actual compiled settings tree.
- Whether a baseline snapshot contains all expected entries.
- Whether baseline is accepted before or after the live tweak.
- Whether multiple real values actually differ between baseline and live state.
- Whether the display `Peek` shows only clip entries or truncates/qualifies them incorrectly.
- Whether the APC callback executed capture in the intended cell.

### Cheap discriminating checks

The next pass should use diagnostics before changing capture logic:

1. Accept baseline for a lane.
2. Change at least three real Euclidean values: pulses, rotation, and duration.
3. Run `session status`.
4. Run `session capture` and inspect `SessionPeek` or serial tree diagnostics.
5. Record:
   - baseline entry count;
   - live entry count;
   - clip entry count;
   - qualified clip lines;
   - target/lane/Scene focus;
   - `last_result`.

There is no confirmed source fix proven by this data yet. The next agent should instrument and prove the real snapshot counts before altering scope or diff code.

## Existing serial diagnostics

The Session serial commands are in:

- [include/debug_console.h](include/debug_console.h#L111)

Useful commands:

```text
session status
session focus <scene 1-10> <lane 1-8>
session lane <lane 1-8> <normal|solo|mute>
session quantize <none|8|4|2|1|1/4|1/8|1/16>
session capture [scene lane]
session launch [scene lane]
session stop [lane]
```

The status command prints target, lane, active Scene, mode, baseline readiness, LED colour, target count, and queue state. It is better than the old code had, but it does not yet print snapshot entry counts or line values. Those should be added for diagnosis.

Suggested future status additions:

```text
lane <n> baseline_entries=<n>
clip <scene> <lane> entries=<n>
clip <scene> <lane> line=<qualified setting line>
live_entries=<n> diff_entries=<n>
```

The existing `session capture [scene lane]` is now also expected to focus the explicit cell before capture.

## APC40 ownership and architecture

### General observation

Some Session-specific policy currently lives in `DeviceBehaviour_APC40MKII`. It is understandable for a first integration, but the behaviour file should not become the permanent owner of every mapping and state-machine rule.

### What should live in `my_libraries/apc40mkii`

The shared library should own:

- USB MIDI device identity and connection callbacks.
- APC constants, control IDs, and channel conventions.
- Receive event parsing and control consumption.
- Protocol-native feedback sending.
- Native colour and blink primitives.
- Track strip, clip pad, transport, bank, and selector LED primitives.
- Generic device state synchronization helpers.
- Parameter input adapters that are independent of Nexus Session.

The `APC40Feedback` class is already on this path:

- [my_libraries/apc40mkii/src/APC40Feedback.h](../my_libraries/apc40mkii/src/APC40Feedback.h)
- [my_libraries/apc40mkii/src/APC40Feedback.cpp](../my_libraries/apc40mkii/src/APC40Feedback.cpp)

`setClipBlink()`, `setButtonBlink()`, and protocol constant mapping belong in this library.

### What should remain app-owned

The Nexus firmware should own:

- Lane assignments.
- Scene/clip storage and baseline snapshots.
- Capture and recall policy.
- Quantize policy.
- Lane Solo/Mute/Activator behavior.
- Mapping between Session lanes and concrete saveable targets.
- TFT content and menu pages.
- How APC actions call Nexus transport, BPM, Record, and pattern APIs.

The existing `SessionController` and `src/session_controller.cpp` already own the correct app-side model. The APC behaviour should be an adapter over that model.

### Recommended split

The standalone library could provide an app-independent `APC40SessionSurface` or `APC40SurfaceAdapter` that receives abstract callbacks such as:

```text
scene x lane press/release
lane track selector press/release
solo/activator/clip-stop press/release
bank navigation
transport state changes
led revision and target state
```

It would translate those into APC constants and MIDI sends.

Nexus could retain Session callbacks that translate abstract actions into:

```text
session_controller.focus(...)
request_session_capture(...)
request_session_recall(...)
session_controller.set_lane_mode(...)
```

This boundary is preferable to moving `SessionController` itself into APC core.

### Immediate APC cleanup

The behaviour file should become smaller first:

1. Move RGB 565 to APC velocity mapping into the library if it is reusable.
2. Move generic surface LED cache and MIDI send batching into the library.
3. Keep only Scene/lane state interpretation in the Nexus adapter.
4. Remove software learn blinking once native or app-transport support is complete.
5. Add explicit receive/send channel convention documentation to the library.

A useful invariant to document is:

- APC receive track/channel values are application 1-based where current code uses them.
- Track-strip outbound channels are zero-based in the fixture and hardware protocol.

## Test audit

### `test/session_host_test.js`

This suite extracts and compiles production `SessionController` code plus extracted menu/request code into a native C++ executable.

It is useful for:

- lane assignment overlap and target ownership;
- baseline validity and invalidation;
- queued capture/recall state;
- capture overwrite and undo;
- memory allocation failure behavior;
- occupied, stale, busy, and no-change outcomes;
- synthetic multi-host capture and recall;
- strict/transactional recall behavior;
- menu control presence and callback wiring.

It is weak for:

- real Euclidean/Turing pattern hosts;
- real saveable tree construction;
- verifying real setting registrations and scope masks;
- real `snapshot_values_equal()` implementations;
- real hardware callbacks;
- real PSRAM and Teensy timing;
- actual clip entry count in firmware;
- object lifetime and duplicate registration behavior.

Its synthetic capture fixture proves that a host with two changed values can produce two entries. It does not prove that real Euclidean/Turing hosts expose that behavior under `SL_SCOPE_SCENE | SL_SCOPE_PROJECT | SL_SCOPE_SNAPSHOT`.

### `test/apc40mkii_host_test.js --session`

This suite extracts the APC behaviour and core into a native C++ fixture.

It is useful for:

- Session transport callbacks;
- lane and grid navigation;
- zero-based lane strip/send assertions;
- lane Solo/Mute/Activator/Clip Stop receive;
- queued state and lane focus;
- learn lifecycle;
- reconnect behavior;
- some native sent LED calls.

It is weak for:

- real USB Midi packets;
- real APC firmware LED interpretation;
- native blink timing on hardware;
- real target registration and capture;
- real menu page state;
- visual TFT output;
- exact RGB velocity rendering.

The suite also contains `#define`-controlled fixture extraction. A passing `--session` run proves behavior of the extracted model under the fixture, not successful real hardware.

### Test honesty

Useful claim:

- `The host suite passes for the modeled capture state machine and lane channel mapping.`

Not currently useful claim:

- `Capture is fixed.`
- `Multiple real pattern settings are captured.`
- `APC native blinking works on hardware.`
- `The APC behaviour is production-validated.`

The host tests should be improved by adding a real saveable pattern fixture or a small integration harness that loads real Euclidean/Turing classes rather than only synthetic `Host` values.

## Recommended immediate implementation diagnostics

Before changing behavior, add code counters or status output for:

```text
baseline_entries
live_entries
diff_entries
baseline capture success
live capture success
clip entry count
clip qualified line
filter exclusions
```

Also add per-setting scope reporting from `SL_SnapshotSet::capture_host()` or a temporary host test.

The serial command `session status` should include entry counts and should not claim a clip is available solely from the cell pointer.

A single real hardware script could report:

1. lane target label;
2. baseline ready;
3. baseline entry count;
4. live entry count;
5. changed entry count;
6. all changed qualified names and values;
7. requested capture result;
8. final clip entry count.

That data would distinguish all likely root causes.

## Recommended next-agent work order

1. Do not change capture scope again before observing hardware.
2. Verify the `SL_SnapshotSet` entry counts for a real Euclidean pattern.
3. Verify each changed Euclidean/Turing setting appears in the saveable tree with the expected scope.
4. Verify the accepted baseline has all real entries and is accepted after the correct operation.
5. Verify baseline and live snapshot values differ by setting pointer and byte value.
6. Print or inspect `replace_with_diff()` result size and lines.
7. Only then change the diff, filtering, baseline timing, or capture request code.
8. Separate APC protocol primitives from Nexus Session application policy.
9. Add real-host capture tests before reconnecting hardware claims.
10. Run a firmware build and hardware verification with several changed settings.

## Known unfinished tasks

- Quantized live launch.
- Clip persistence.
- Saving lane assignments and clips.
- APCMini Session mode.
- Native clip blink hardware confirmation.
- Complete TFT/APC target colour verification.
- Complete capture entry diagnostics.
- Real-host Euclidean/Turing capture test.
- APC Session surface architecture extraction.
- Clip history and project reset persistence policy.

## Prompt context for a more thorough agent

A follow-up agent should be instructed to challenge prior claims and use this evidence hierarchy:

1. Real hardware observation is highest priority.
2. Firmware build and serial output are next.
3. Native tests with real classes are next.
4. Synthetic host tests are supporting evidence only.
5. Source analysis is hypothesis generation, not proof.

The agent should not report a fix until it has reproduced the real one-entry symptom or disproved the capture scope/diff hypothesis with real setting entry counts.

It should also be expected to propose a smaller architecture change and add tests that cover real saveable hosts before moving Session callbacks out of the APC behaviour file.
