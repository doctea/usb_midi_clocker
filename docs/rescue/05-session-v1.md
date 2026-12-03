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

- **Lane** = one DeviceBehaviour, picked from a short, hand-chosen list (EucDrums, FlexiArp, Turing… to start). 8 lanes.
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

**Status:** written (not yet built). Run through [docs/apc40-probe-checklist.md](../apc40-probe-checklist.md).

Questions it answers:
- Pads and Scene Launch: each effect channel (solid, flash, pulse, blink) and its rate. Do they need MIDI clock?
- Single-colour buttons (Record Arm, Solo, Activator, Track Select, Clip Stop, device buttons, Bank…): what velocities 0, 1, 2 and 3 do.
- A/B: off / yellow / orange.
- Rings: setting values and ring styles. Does the knob carry on from the set value? Mode 1 vs Mode 2.
- The **Bank** button: does it change what the 8 device buttons send?

### 1. Clear the ground
Remove the old Session code. It stays safe in the `rescue/…` tag. I'll show you the Session hooks in seqlib and saveloadlib before deciding whether they stay.

Keep the EucDrums lock helpers (`get_lock_target()` and friends): the APCMini lock pads and the new direct controls use them.

**Status:** done (commits bd43eff and 20f40b6), not yet built. The seqlib/saveloadlib hooks are still to review. Side effect: **MIDI Learn on the APC40 is back on the SESSION button**, as it was before the prototype.

### 2. Lanes
- Assign behaviours to 8 lanes from the menu, choosing from the short list.
- Assignments are saved, so testing is easy.
- Track Select selects a lane, with LEDs showing which one.

### 3. Lock
- Record Arm toggles the lane's lock, and its LED shows it.
- The lock hook is implemented for EucDrums, Turing and FlexiArp.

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

Now much smaller: the direct-controls work ([docs/direct-controls.md](../direct-controls.md), reviewed in [06-direct-controls-review.md](06-direct-controls-review.md)) already edits base values from the device knobs, with feedback. What's left is replacing its fixed layout (bank N = patterns 2N-2 and 2N-1) with "follow the selected lane".

---

## Still to decide (when we reach that step)

- Exactly which behaviours go on the lane list.
- Clips: RAM only at first, or saved with the project straight away?
- Pad colours: the lane's behaviour colour, plus which effect means what.
- Whether revert should keep or discard tweaks made while a clip is playing (current plan: discard, unless committed).
