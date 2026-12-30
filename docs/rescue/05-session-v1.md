# Session: version 1

What we're actually building, in small steps. Everything else lives in [04-session-vision.md](04-session-vision.md).

**What to do next:** [10-next-steps.md](10-next-steps.md).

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
- **Device-knob direct editing** (`ENABLE_APC40_LANE_KNOBS`) is the default wherever the APC40 features are enabled (currently `pcb_studio`).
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

**Status:** done and tried on the hardware. Per-behaviour details for the later steps are drafted in [07-lane-profiles.md](07-lane-profiles.md).

How to try it:
- **Project > Session** page: set "Lane 1" to Euclidian Rhythms, and so on.
- **Serial:** `lanes`, `lanes candidates`, `lanes assign 1 1`, `lanes select 2`.
- **APC40:** press Track Select 1–8. That button lights, and the screen flashes "Lane N: …".
- **Saving:** save the project, reload it, and check the lanes come back.

### 3. Lock
**Status:** done and tried on the hardware.

- **Record Arm = lock.** The lane keeps its current variation: the sequencer's **seed is locked**, so each phrase replays the same mutations. Modulation and the knobs still work. LED **solid**.
- **Holding Record Arm, or Shift + Record Arm = freeze.** Nothing changes: no mutation, no modulation. Knob turns are kept, and heard on unfreeze. LED **flashes** (timed in software).
  - A press acts at once where it can't be wrong; holding (~400 ms) then upgrades to freeze. A locked lane unlocks on release, so the seed lock isn't dropped on the way to freeze.
- **Freeze keeps the seed locked too**, so going back to lock keeps the same variation.
- Lock works on EucDrums and FlexiArp. Turing has no seed, so it only freezes.
- **Progression (in the 2026-12-12 jam build, not yet checked on its own):** lock or freeze holds the chord that's playing. The song carries on underneath, and on unlock the lane rejoins it at the next bar, where it would have been. Saved with the project (see the caveats above).
- **Knobs that won't be heard show it**: see [session-knobs.md](../session-knobs.md).
- **Caveats:**
  - Lock relies on "Reset before mutate" being on (the default).
  - **Saved with the project (written 2026-12-13, built, not checked on its own):** Euclidean lanes save lock or freeze and the variation they hold; Progression saves whether its chord is held, and which. The patterns' own lock flags are only saved in scenes, so before this neither lock nor freeze survived a project reload.
  - Turing's freeze isn't saved yet: its notes aren't saved with the project, so a reloaded freeze would hold different notes.
- Also: Session page "Lock selected lane", serial `lanes lock <n> [on|off]`, and a flash "Lane N: <behaviour> locked/unlocked".

**How freeze works in seqlib (for reference):** a Euclidean pattern keeps three sets of values:
- `default_arguments`, the saved values, which the menu and knobs edit;
- `arguments`, the working base, which mutation changes;
- `used_arguments`, the base plus modulation.

A locked pattern blocks mutation and recalculation (`is_frozen()`), so modulation is held too. Edits while locked only change the saved values, and are applied on unlock. (`lock_allows_modulation` is an opt-in that lets modulation through a lock. Session doesn't use it.)

### 4. Mute and solo
Activator and Solo, audible, via routing pauses, with LEDs.

**Status:** done and tried on the hardware. Mute/solo silence connections separately from hand-set pauses, and are saved with the project. Shift = at the next bar. Connections not on a lane have a "Follow solo" setting. A Solo tap solos just that lane; hold one Solo to add others. How it works: [session-mute.md](../session-mute.md).

### 5. Clips
- Press an empty pad to keep the lane's current state there.
- Press a full pad to launch it at the next bar. It remembers what it replaced, so **Clip Stop** reverts.
- Another pad in the same lane switches. Shift + active pad commits tweaks into it.
- Pad colours and effects show: empty, stored, playing, queued.

**Status:** C1 done and tried on the hardware: pads store, launch and stop clips, with lights in the lane's colour. Hold a pad = launch at the phrase; Clip Stop = home; Shift + Clip Stop = let go. Clips hold the variation too, and never change lock or freeze. 10 rows, one per song section, scrolling with the Scene Launch buttons. How it works: [session-clips.md](../session-clips.md).
- **Done, in the 2026-12-12 jam build:** C2 clips saved with the project; C3 a playing pad pulses once the lane is tweaked; C4 Scene Launch launches that row's clips (the section only: now Stop All Clips + Scene Launch); hold Clip Stop + pad deletes a clip. A project with no clips gets row 1 filled with every lane's starting state when it loads.
- **Written after the jam, built, not checked one by one:** row 1's starting state shows as playing (so tweaks pulse it); Euclidean densities apply straight after a project load or clip launch (they waited for the next mutation); Turing steps capped at 64 (above that it wrote past its note array and crashed).
- **2026-12-17/18, built; loading and saving work on the hardware (2026-12-27):**
  - **Clips are the source of truth.** Loading a project launches row 1, and lanes with no clip there keep the project's settings. See [08-projects-scenes-clips.md](08-projects-scenes-clips.md).
  - **Saving asks about unstored tweaks** (the pulsing pads): store them into their pads, save without them, or cancel. Console: `clips unstored`, `clips keep`.
  - **Faster, with no heap:** clips use a fixed 384KB pool. A project load went from about 180ms to 33ms; launching row 1 takes about 4ms.
  - **Prepare, then switch:** a project's clips can be prepared while the current ones play, then switched in quickly. "Load at the next phrase" uses this (built, not tried yet).

### 6. Scenes
Scene Launch queues a song section, with correct RGB LEDs.

**Status:** first slice done and tried on the hardware. Lights fixed (playing = green, queued = blinking green), and the rules moved out of the APC40 code so the menu and a `scene` console command share them. How it works: [session-scenes.md](../session-scenes.md).

### 7. Device knobs: first page
The device knobs follow the selected lane. Start with **one page for EucDrums** (4 densities, mutation amount, seed lock…).

**Status:** 7a done and tried on the hardware. Brought forward ahead of steps 4–6, at your request.
- The device knobs follow the selected lane, a page per device bank button. How they behave: [session-knobs.md](../session-knobs.md).
- EucDrums: page 1 "Groups", then two patterns per page.
- **7b:** pages for FlexiArp, Turing, Skulpt, Neutron and Progression, in this order:
  1. **Done, tried on the hardware: a shared base class for EucDrums and FlexiArp** (your request). Both are a Euclidean sequencer plus an output processor, and most of their code is the same. The shared parts (sequencer set-up, tick/loop, lock, parameters, saving, menus, and the knob pages) move into one base. Each keeps its own outputs, label and note routing. Saved setting names stay the same, so old projects still load. FlexiArp then gets the same knob pages as EucDrums with no new page code.
  2. **Done, tried on the hardware: Turing.** Kept simple, at your request: two pages of patterns (probability, steps, duration, mutation lock amount), then two pages of outputs (low, high, drop/wrap mode, octave). Freezing also holds its modulated steps and duration, like the Euclidean lanes. A free page is left for a "combined" output later: one routing source carrying all 4 patterns' notes, with its own note limits.
  3. **Done, tried on the hardware: Neutron.** One page: Low · High · Mode / Drone · MGun. The three note-limit knobs are now one shared group, used by Turing's outputs too, so they work the same everywhere (your request).
  4. **Done, used in the 2026-12-12 jam: Skulpt and Progression.** Skulpt: three pages (Tone, FX, Voice with the note-limit knobs). Progression: one page "Harmony" (key walk, root, mode, chord rate; three octaves). Progression clips hold the key, so a clip there is a key change (your call, 2026-12-12: try key-by-clip rather than key-by-scene).
  5. **Done, tried on the hardware: FlexiArp outputs.** After "Groups", one page per channel: pattern N on the top row, output N on the bottom row (base degree, next mode, change every, octave).

---

## Decided for clips and scenes (2026-12-06)

- Clips are **saved with the project** early, straight after the clip basics.
- **Clip Stop drops tweaks**; Shift + pad stores them into the clip.
- A playing pad **pulses slowly when the lane no longer matches its clip**.
- A clip can launch on a frozen lane; the lane stays frozen.
- **Scene Launch = song section + that row's clips.** Section only = hold Stop All Clips + Scene Launch (it was Shift, which now stores modulation). Empty slots don't stop anything.
- Deleting clips from the hardware comes later (idea: hold Clip Stop + press a pad).
