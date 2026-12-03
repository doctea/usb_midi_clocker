# Review: the direct-controls work (2026-12-03)

My review of the other agent's commits, checked against the Session plan. Each point has a **You:** line.

Commits reviewed:
- `usb_teensy_clocker` c7911b2
- `foundling` 3c4a241
- `seqlib` eeb81b6
- `mymenu` 14e5751 (and the flash reorganisation fb148c2)
- `apc40mkii` f32345d

---

## Verdict: good, and it fits the plan

- **The model is small and clean.** `DirectControl` reads, validates, writes and formats one plain value. `DirectControlHost` lists them. No UI or hardware inside. It's exactly the "edit base values directly" piece that v1 step 7 needed.
- **One write path.** The Euclidean menu widgets now go through the same controls as the knobs, so they can't drift apart.
- **Feedback is deferred properly.** Knob turns only record what happened. The flash messages are built later in `loop()`, not inside the USB callback.
- **No dependency on the old Session code**, with one small exception: `get_pattern()` uses `get_lock_target()` in the EucDrums behaviour. That came from the Session era, but the APCMini lock pads use it too. **I'll keep it when removing Session** (and `get_lock_target_count()` and `set_all_patterns_locked()`).

**Effect on our plan:** v1 step 7 gets much smaller. Instead of building direct editing, we turn the current *fixed* mapping (bank N = patterns 2N-2 and 2N-1) into "device knobs follow the selected lane". The agent's own doc already says "Session will become a mapper".

---

## Things to decide or watch

### 1. The flag is on for every build
`-DENABLE_APC40_EUCLIDEAN_DEVICE_KNOBS` was added to the shared `[env]` build flags. As a result:
- the 64 device knobs are **no longer modulation sources**;
- any saved modulation slot that used a device knob **comes back empty** when that project loads.

The faders and track knobs are unaffected. This matches the "three jobs" split from the feedback doc, so I think it's the right direction. Just be aware that old projects using device-knob mappings will lose those slots.

**You:**

### 2. Turning a knob on a locked pattern
The seqlib change makes a locked pattern hold off recalculating its rhythm until it's unlocked. Before, the change was simply lost, so this is an improvement. But turning a knob on a locked pattern **flashes the new value while the sound stays the same** until you unlock it.

The agent also left a comment wondering whether lock should still allow modulation. Today, locked patterns already ignore modulation; that hasn't changed.

**Suggestion:** decide this at v1 step 3 (lock). Options:
- (a) Knobs on a locked pattern are refused, and flash "Locked".
- (b) Keep the current behaviour, but flash "Locked: applies when unlocked".

**You:**

### 3. Small things
- **Ring updates:** `update_device_knob_rings()` checks all 64 knobs (8 banks × 8) on every loop, but only the current bank is visible. It's cheap, but could be limited to the current bank. I'll tidy this when the mapping becomes lane-aware.
- **Patterns 16–19** (5 of the 20) have no knobs yet. That's expected with 8 banks × 2.
- **The APC40 behaviour additions** use spaces, single-line `if (…) return;` and long lines, so they don't follow your style guide. The foundling and seqlib parts do. It'll be rewritten in step 7 anyway.
- **The `#undef` trick is fragile.** It turns off `ENABLE_APC40_DEVICE_KNOBS`, but the library header switches it back on if `ENABLE_APC40_EXTENDED_INPUTS` is ever set. Nothing sets that today, so it's safe for now.
- **Loose ends:**
  - `apc40mkii` has an **uncommitted README** documenting the new callbacks; it should be committed.
  - `seqlib` has an **untracked** `test/control_binding_host_test.py`, probably a leftover.
- **Tests:** more Python/JS host tests were added (foundling, seqlib, mymenu). They do compile the real classes, so they're better than the old regex-extraction ones. Still worth deciding how you want tests done from here, per inventory item B15.

**You:**

---

## 4. Leftover Session hooks in seqlib and saveloadlib (added 2026-12-03)

These were left in place when the Session prototype was removed. Nothing in the app uses them now.

- **saveloadlib:** in-memory snapshots of a settings branch (`capture_host`), applying them all-or-nothing (`apply_strict`), plus diff/transition helpers. All of it came in your "snapshotting diffs" commit `b577971`, which you listed as a keeper (A6).
- **seqlib:** "prepare, then commit" support for the pattern **output selector** and the **Turing note array**, so they can be snapshotted and restored in memory.

**Recommendation: keep it all.** It's exactly what clips need:
- "keep a good bit" = snapshot the lane;
- launch = apply all-or-nothing;
- revert = a snapshot of what the launch replaced.

It already handles Turing notes. Only the diff/transition helpers were specific to the old baseline design. They're harmless, and can be trimmed later if clips end up not using them.

**You:**
