# Clips

**Pads are memories of a lane: its settings and its current variation.**
Press an empty pad to remember how the lane is now. Press a full pad to bring
it back at the next bar; hold it to bring it back at the next phrase.
**Clip Stop takes the lane home**: back to how it was before you started
launching. **Shift + Clip Stop lets go**: the lane keeps its sound and stops
following clips.

Three rules:
- **Storing never changes what you hear.**
- **Lock and freeze belong to Record Arm.** Clips never change them. A free
  lane mutates on from the clip's variation at the next phrase; a locked or
  frozen lane stays on it.
- **A bright pad means the lane was last set from it**, even if you've tweaked
  it since.

Each lane has 10 clip slots, one per song section. The APC40's 5 pad rows show
the 5 slots that line up with the Scene Launch buttons, so they scroll with
Bank Select.

## An example

The lane starts at settings S0.

| You do | Pad A | Clip Stop | You hear |
|---|---|---|---|
| Tweak → S1 | off | off | S1 |
| Press empty pad A | dim | off | S1 (no change) |
| Tweak → S2 | dim | off | S2 |
| Press A | blinks | off | S2 until the bar |
| …at the bar | bright | on | A. Home is now S2 |
| Tweak → S3 | bright | on | S3 |
| Press Clip Stop | bright | blinks | S3 until the bar |
| …at the bar | dim | off | S2 (home); flash "home" |

If you store, launch and stop without tweaking in between, nothing changes,
because each step brings back what's already playing.

## On the APC40

- **Empty pad:** store the lane as it is now.
- **Stored pad:** launch it at the next bar. Pressing the bright (playing) pad
  again launches it again, which undoes any tweaks since.
- **Hold a stored pad:** launch it at the next phrase instead (blinks slowly).
- **Tap a blinking pad:** don't launch it after all. Holding it waits for the
  phrase instead.
- **Another pad in the same lane:** switches at the bar. Home stays the same.
- **Shift + pad:** store the lane there now, replacing what was stored. This is
  how you keep tweaks.
- **Clip Stop:** at the next bar, go home. Tweaks made since are dropped.
- **Shift + Clip Stop:** let go, straight away. No change in sound; the pad
  goes dim and home is forgotten.
- With the clock stopped, launches and Clip Stop happen at once.

**Lights:**
- Pads are in the lane's colour: off = empty, dim = stored, blinking =
  launches at the bar (slow: at the phrase), bright = playing.
- Clip Stop: on = a clip is playing, blinking = going home at the bar.

## What a clip holds

- The lane's settings: base values, not modulation (modulation slots and
  ranges stay as they are).
- The variation: a Euclidean lane's mutations (its seed), a Turing lane's notes.
- Not the lock or freeze: those stay as Record Arm set them.

## Good to know

- Putting a different behaviour on a lane deletes that lane's clips (flash
  "clips cleared").
- A pad on an empty lane flashes "nothing on this lane".
- Clips aren't saved with the project yet; that's the next step.
- Deleting a clip: console only for now (`clips clear`).

## Console (for debugging)

- `clips`: the grid (`.` empty, `o` stored, `q` queued for the bar, `Q` for
  the phrase, `P` playing) and memory used;
- `clips press <lane> <row> [phrase]`, `clips store|clear|info <lane> <row>`;
- `clips stop <lane>`, `clips letgo <lane>`;
- `clips info` lists every setting a clip holds.
- `clips scope <lane>` lists the lane's settings that a scene saves but
  clips leave alone.

## For developers

- Press, hold, release and bar rules: `include/session/clip_lane.h`, tested
  by `test/native/clip_lane_test.cpp`. Press and hold use
  `include/session/launch_button.h`, the same as Scene Launch.
- Storing and launching: `SessionClips` in `include/session/session_clips.h`
  and `src/session/session_clips.cpp`.
  - A clip is an `SL_SnapshotSet` (saveloadlib) of the lane's behaviour at
    `SL_SCOPE_CLIP`.
  - **What goes in a clip is decided where each setting is registered.**
    Add `SL_SCOPE_CLIP` next to `SL_SCOPE_SCENE` for the sound: patterns,
    densities, note limits, parameter values, the variation.
  - Leave it off things a launch must not change: lock and freeze
    (`locked`, `lock_allows_modulation`), modulation slots, parameter
    ranges, and wiring (MIDI channels, CC numbers, inputs, which output a
    pattern plays).
  - Settings registered with no scope default to `SL_SCOPE_ALL`, which
    includes `SL_SCOPE_CLIP`.
  - Microlidian's snapshots use the same tag, for the whole device.
  - Clips are kept in PSRAM when there is some.
- Presses only record what to do. `SessionClips::loop()` (called from
  `session_loop()`) stores clips, and launches them during the last tick
  before the bar, or as soon as it can after if the main loop missed that
  tick.
- A launch calls the behaviour's `begin_clip_launch()`, applies the snapshot,
  then calls `end_clip_launch()` (`behaviour_base.h`).
  - **EucDrums / FlexiArp** (`behaviour_euclidian_base.h`): unlock, apply,
    replay the stored "Variation" (seqlib's `apply_variation()`), then lock
    again on it.
  - **Turing** (`behaviour_turingmachine.h`): unfreeze, apply (its notes are
    clip-scope settings), freeze again.
- APC40: `behaviour_apc40mkii.h`, under `APC40_SESSION_CLIPS` (Session on,
  `ENABLE_APC40_CLIP_PADS` off). Lane colours go through the apc40mkii
  library's `APC40Palette.h`.
