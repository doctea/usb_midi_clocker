# Session: version 1

What we're actually building, in small steps. Everything else lives in [04-session-vision.md](04-session-vision.md).

**Rules for every step:**
- Small enough to understand in one sitting.
- You build it and try it on the hardware before the next step starts.
- It follows your C++ formatting guide.
- APC40 code only translates button presses. Session logic lives in its own place. Menu, APC40 and serial console all call the same functions.
- Heavy work happens in the main loop, never in USB or clock callbacks.
- A few small C++ tests for the logic, run against the real code. No regex-extraction test scripts.

---

## Decided

- **Lane** = one DeviceBehaviour, picked from a short, hand-chosen list. 8 lanes. The list:
  - **Generators:** EucDrums, FlexiArp (its patterns *and* its outputs), Turing, Progression.
  - **Destinations:** Skulpt, Neutron. Neutron is a simple first test case: NoteLimit, Drone and MachineGun.
- **Device-knob direct editing** (`ENABLE_APC40_EUCLIDEAN_DEVICE_KNOBS`) is the default wherever the APC40 features are enabled (currently `pcb_studio`).
- **Clip grid** is always available. Clips launch independently of scenes (Ableton-style).
- **A clip** stores the lane's base values and settings. **Not its modulation mappings.**
- **Lock** is a small optional hook per behaviour. One lock per lane in v1, but designed so it can grow to several.
- **Mute/solo** pauses routing connections: outgoing ones for generators, incoming ones for destinations.
- **Scenes ≈ song sections**, launched by Scene Launch at the end of the phrase.
- **APC40 strip:** Record Arm = lock, Activator = mute, Solo = solo, Track Select = select lane, Clip Stop = revert.

## Steps

*(Done first, out of number order: step 1, so the probe has fewer old LED writers to fight with.)*

### 0. APC40 probe (serial console)
`apc …` commands in the firmware's serial console. Each one sends a single LED or ring message so you can see what the hardware really does, all in one sitting, with no cable swapping. The answers go into a short "verified behaviour" note in the library.

**Status:** done and run on the hardware. Results are in [docs/apc40-probe-checklist.md](../apc40-probe-checklist.md), summarised in `my_libraries/apc40mkii/VERIFIED_BEHAVIOUR.md`.

Questions it answers:
- Pads and Scene Launch: each effect channel (solid, flash, pulse, blink) and its rate. Do they need MIDI clock?
- Single-colour buttons (Record Arm, Solo, Activator, Track Select, Clip Stop, device buttons, Bank…): what velocities 0, 1, 2 and 3 do.
- A/B: off / yellow / orange.
- Rings: setting values and ring styles. Does the knob carry on from the set value? Mode 1 vs Mode 2.
- The **Bank** button: does it change what the 8 device buttons send?

### 1. Clear the ground
Remove the old Session code. It stays safe in the `rescue/…` tag. I'll show you the Session hooks in seqlib and saveloadlib before deciding whether they stay.

Keep the EucDrums lock helpers (`get_lock_target()` and friends): the APCMini lock pads and the new direct controls use them.

**Status:** done (commits bd43eff and 20f40b6). The seqlib/saveloadlib hooks were reviewed and are kept, because clips will use them. Side effect: **MIDI Learn on the APC40 is back on the SESSION button**, as it was before the prototype.

### 2. Lanes
- Assign behaviours to 8 lanes from the menu, choosing from the short list.
- Assignments are saved, so testing is easy.
- Track Select selects a lane, with LEDs showing which one.

**Status:** written (fd493c6), not yet built. Per-behaviour details for the later steps are drafted in [07-lane-profiles.md](07-lane-profiles.md).

How to try it:
- **Project > Session** page: set "Lane 1" to Euclidian Rhythms, and so on.
- **Serial:** `lanes`, `lanes candidates`, `lanes assign 1 1`, `lanes select 2`.
- **APC40:** press Track Select 1–8. That button lights, and the screen flashes "Lane N: …".
- **Saving:** save the project, reload it, and check the lanes come back.

### 3. Lock
- Record Arm toggles the lane's lock, and its LED shows it (solid; the hardware can't blink Record Arm).
- The lock hook is implemented for EucDrums, Turing and FlexiArp.

What lock should mean, from your answer in the review doc:
- Editing a locked pattern **updates the stored value, display and feedback**. The feedback should also show that it's locked and not taking effect yet.
- **Modulation still applies, on top of the values from when it was locked.**
- The **seed, and so the mutation, stays fixed** while locked.
- Maybe two kinds of lock: **"freeze"** (no modulation, no mutation, which is today's behaviour) and **"lock"** (modulation allowed, no mutation or edits).

This differs from today, where a locked Euclidean pattern skips recalculation entirely, so modulation is frozen too.

**Changed (2026-12-06), replacing the 2026-12-04 decision:**
- **Record Arm = lock.** The lane keeps its current variation, because the sequencer's **seed is locked**, so each phrase replays the same mutations. Modulation and the knobs still work. The LED is **solid**.
- **Shift + Record Arm = freeze.** Nothing changes: no mutation, no modulation. Knob turns are kept, and are heard on unfreeze. The LED **flashes**, timed in software.
- **Each button turns its own mode on, or off if the lane is already in it.** So Shift on a locked lane freezes it, and plain Record Arm on a frozen lane goes back to lock.
- **Freeze keeps the seed locked too**, so going from freeze back to lock keeps the same variation.
- Lock is available on EucDrums and FlexiArp. Turing has no seed, so both buttons freeze it.
- **Knobs that won't be heard show it.** Their ring becomes a single dot instead of a bar, and their flash says why, e.g. "(frozen)" or "(master x0)". The shuffle knobs aren't affected by freeze, because shuffle is shared by the whole system.
- **Caveats:**
  - Lock relies on "Reset before mutate" being on (the default). With it off, mutations still pile up each phrase.
  - The seed lock isn't saved with the project yet, but freeze is.
- seqlib's `lock_allows_modulation` (b6f92bd) is no longer used by Session; it can be removed later.
- **Naming:** "lane behaviours" for the behaviours that can go on a lane.

**Split into two parts (as first planned):**

- **3a: done, not yet built.** The lane lock uses the patterns' *existing* lock (i.e. "freeze").
  - Record Arm N toggles lane N's lock. Its LED is lit while the lane is locked, and follows locks made elsewhere too.
  - The screen flashes "Lane N: <behaviour> locked/unlocked".
  - Session page: "Lock selected lane". Serial: `lanes lock <n> [on|off]`.
  - Works for EucDrums, FlexiArp and Turing (all their patterns at once). The other lanes have nothing to lock, so Record Arm stays dark.
- **3b: superseded** by the seed-lock version above (kept for the notes on how patterns work). "Lock but let modulation through", as an opt-in in seqlib, so Microlidian keeps today's behaviour. How the code works today, per Euclidean pattern:
  - `default_arguments` are the saved values (menu and knobs edit these, and copy them into the working base).
  - `arguments` is the working base. Mutation changes it, and modulation reads from it.
  - `used_arguments` is the base plus modulation, which is what gets calculated into the rhythm.
  - Lock already blocks mutation, and the per-phrase reset to the saved values. It *also* blocks recalculation, which is why modulation freezes.

  So "lock" (rather than "freeze") would mean:
  1. **Recalculation still runs**, so modulation applies on top of the locked base.
  2. **Edits while locked only change the saved values.** The working base keeps its locked values, and the edits are copied in on unlock.
  3. **The seed doesn't need locking**, because it only drives mutation, and lock already blocks that.

  Turing: a locked pattern already stops changing its notes, and its probability only matters for mutation, so "lock" and "freeze" are the same there.

### 4. Mute and solo
Activator and Solo, audible, via routing pauses, with LEDs.

### 5. Clips
- Press an empty pad to keep the lane's current state there.
- Press a full pad to launch it at the next bar. It remembers what it replaced, so **Clip Stop** reverts.
- Another pad in the same lane switches. Shift + active pad commits tweaks into it.
- Pad colours and effects show: empty, stored, playing, queued.

### 6. Scenes
Scene Launch queues a song section, with correct RGB LEDs.

### 7. Device knobs: first page
The device knobs follow the selected lane. Start with **one page for EucDrums** (4 densities, mutation amount, seed lock…).

**Status:** 7a done, not yet built. Brought forward ahead of steps 4–6, at your request.
- The device knobs follow the selected lane.
- Device bank button N shows knob page N.
- Selecting a lane or page flashes the page name and its 8 labels in 2 rows of 4.
- EucDrums: page 1 "Groups" (density groups 1–4 / master density, mutation, shuffle 1–2), then two patterns per page.
- Needs mymenu `session-v1` (flash boxes sized to content at the bottom of the screen; `\n` line breaks).
- **7b (next):** pages for FlexiArp, Turing, Skulpt, Neutron and Progression.

Now much smaller: the direct-controls work ([docs/direct-controls.md](../direct-controls.md), reviewed in [06-direct-controls-review.md](06-direct-controls-review.md)) already edits base values from the device knobs, with feedback. What's left is replacing its fixed layout (bank N = patterns 2N-2 and 2N-1) with "follow the selected lane".

---

## Still to decide (when we reach that step)

- Clips: RAM only at first, or saved with the project straight away?
- Pad colours: the lane's behaviour colour, plus which effect means what.
- Whether revert should keep or discard tweaks made while a clip is playing (current plan: discard, unless committed).
