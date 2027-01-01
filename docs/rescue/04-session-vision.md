# Session: the vision

Everything we'd like Session to become some day. **Nothing here is committed.** Ideas move from here into [05-session-v1.md](05-session-v1.md) only when we decide to build them.

Sources: your notes in [02-session-design.md](02-session-design.md), your original brief, and our discussion in [03-design-feedback.md](03-design-feedback.md).

---

## Why

Make Nexus6 jammable:
- hear something good, keep it, come back to it later;
- give a jam structure: peaks and troughs, a rough roadmap so loops don't go on too long;
- try things out and revert nicely;
- shape the performance with mapped controls, recorded automation, transitions and risers.

## Structure

- **Hierarchy:** System → Project → Scenes → Clips. Later, maybe Project/Set → **Songs** → Scenes, with a running order.
- **Scenes** set the musical context (chords, key, scale, time signature, tempo, half/double time). Each setting is optional ("leave as is"), so you can mix chords from one with the key from another. Clips might adapt to the scene they're launched into.
- **Songs and Sets:** sequence, reuse and recombine saved songs, scenes and clips. Build an hour-long set from existing material at the start of a jam.
- **Generated roadmaps:** randomly generate broad parameters for a jam (keys, scales and changes cycling over an hour), then adjust as it unfolds.
- **Collaboration:** several people manipulating different elements at once.
- **Pre-load from SD** and apply when needed. **"Show me what this will change"** before launching.
- The arranger playlist may stay for linear arrangement. The 16 project snapshots fold into Scenes, or get retired.

## Lanes

- **More than 8 lanes**, scrolled with the bank arrows one column at a time.
- **A lane can target one part** of a behaviour (e.g. one Euclidean pattern), not just the whole behaviour.
- **Multiple locks per lane**, e.g. EucDrums locked per **Density Group** as well as a whole-lane lock. Each lock has its own indicator. The controls for this still need designing.
- **Fader → mutation amount** (Turing Machine style): 0 = locked, middle = gradual change, full = always changing. This already works through MIDI Learn ("Mutation amount", Turing "probability"). Later, a lane could suggest it as a default mapping.
- **Mutating settings for more behaviours**, e.g. chord progressions that mutate and can be locked when one is good.

## Clips

- **Two value sets per pad** (original vs tweaked), with the **A/B** button and its yellow/orange LED showing which is active.
- **Clips that include or exclude modulation mappings**, by choice. Or a dedicated **mapping lane**, or mappings scoped separately from clips and scenes altogether.
- **Snapshot the modulation values** at capture, and let current modulation take over on recall.
- **Automation clips:** record and play back control movements.
- **Note or loop clips** (e.g. looper slots).
- **Momentary or "fill" pads:** hold to play, release to return.
- **Morphing:** glide between two clips over N bars.
- **Follow actions:** what plays next after a clip or scene.

### Blending between clips and scenes (idea, 2026-12-10)

Glide from one clip or scene to the next over some time, instead of snapping.

- **Possible ways to ask for it:**
  - a "glide time" setting, e.g. Shift + a knob (0 = snap, as now);
  - press a pad while holding another = glide between them.
- **What would blend:** number settings (densities, probabilities, note limits).
  On/off and choice settings (steps, outputs) would switch at the end.
- **The variation can't blend**, so it would change at the start.

**You:** which way of asking for it feels right, when we get to it.

### Preparing the next clip without hearing it (idea, 2026-12-12)

Set up what comes next while the current sound carries on, then move to it when ready.

- **"Prepare" on a lane:**
  1. The lane keeps sounding as it is, and its state now is kept aside.
  2. Knob edits are silent.
  3. A pad press stores the edits there.
  4. Leaving prepare puts the lane back exactly as it was. Launch the pad or its row later.
- **The hard part is "silent":**
  - Freeze already makes edits silent on Euclidean and Turing lanes.
  - Synth lanes (Skulpt, Neutron) send their changes straight out as CCs.
  - On Progression, the key changes at once.
  - These would need a "hold outputs" hook per behaviour, like the clip-launch hooks.
- **Going back** can reuse what Clip Stop's "home" does.
- **A whole row:** prepare several lanes into the same row, then Scene Launch it.
- **Show it:**
  - the lane's Record Arm in a distinct colour;
  - the target pad blinking;
  - a screen line such as "preparing lane 2 → clip 3".

**You:** one lane at a time, or a global "prepare mode" where every edit is silent until you leave it?
**You:** which gesture enters it?

## The APC40 surface

### Device knobs ("lane remote control")
- They follow the selected lane and edit **base values** directly. Each behaviour offers **pages** of up to 8 controls. (Another agent is currently working on direct value editing.)
- **The 8 device buttons can show and select the page**: lit button = current page.
  - My understanding of the hardware (to be confirmed with the probe tool): the printed labels (Device ◀▶, Bank ◀▶, On/Off, Lock, Clip/Dev View, Detail View) are the **normal** functions. The **Bank** button next to Shift switches those 8 buttons into numbered **1–8** selection. The protocol hints at this by numbering them (1)–(8). If so, we get both: printed functions normally, page select 1–8 in Bank mode, with the Bank LED showing which mode is active.
- **Device Lock** pins the knobs to a lane. **Dev On/Off** could enable or disable the page's controls. **Clip/Dev View** could cycle pad modes. **Detail View** could jump the screen to the matching menu page (e.g. that Euclidean pattern's page).
- **Context awareness:** pages adapt to the current scene or clip.
- **Mapping presets:** save device-knob layouts per system or per project.
- **Show modulation on the rings:** show the base value while turning and for a short time after, then the modulated value. Later.

### Pads and buttons
- **Pad modes:** clips, routing matrix, chord editor (like the APCMini's), drum parts…
- **Routing matrix mode:** pad = connection, colour/animation = state.
- **Shift feedback**, e.g. flash the transport LEDs while Shift is held.
- **Rich LED states** from the RGB colours and the solid, flash, pulse and blink effects, for clips, the routing matrix and more.

## Mute and routing

- Mute and solo cover drums, bass, chord synths, leads, **and modulations**.
- **Stored routing sets**, possibly as part of scenes.
- Fine-grained routing toggles (e.g. FlexiArp 1 → CV 1+2).

## Parked from the lane-profile review (2026-12-04)

- **Device knobs editing modulation slots** (amounts, polarity). Needs careful UI design.
- **Extra jobs for the device buttons** (shift layers, on/off settings), if it can be made clear.
- **Only 2 shuffle groups** instead of 4 (check saved projects first).
- **Progression:**
  - an "alt pad mode" for switching progressions;
  - clips that store or modify progressions;
  - controls for key, scale, harmony walk, chord type, inversion, voicing, harmonic rhythm.
- **Neutron / MIDI bass:**
  - drone lengths (half bar, bar, several bars);
  - more machinegun options;
  - a modulatable machinegun rate.
- **FlexiArp outputs:** more settings than one page holds, via shift layers or context pages.
- **Hanging notes:** keep a running list of anywhere notes can get stuck, and fix them.

