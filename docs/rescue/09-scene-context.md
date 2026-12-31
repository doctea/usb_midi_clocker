# Scene context: design (draft, 2026-12-18)

A scene row (Scene Launch N) is a song section plus that row's clips. This note is about giving it a **context** too: settings it changes while it plays. It follows on from [08-projects-scenes-clips.md](08-projects-scenes-clips.md). Only the modulation part is built (see below). Open questions have a **You:** line.

---

## What a scene holds today

- **The section:** its chord grid (Progression's arranger).
- **That row's clips.**
- Nothing else. The 16 "snapshot" slots are separate. Each holds the whole setup, including the lanes' sound, which clips now own.

## The idea in one breath

> A scene's context is **the settings that differ from the project**, stored when you say so. When the scene starts, they're applied, then its clips launch. When another scene starts, they go back to the project's values, then the new scene's context applies.

So the chain from 08 (clip → scene → project → system) happens by itself:
- **A clip** sets its lane's sound.
- **A scene** sets anything else it changed.
- **The project** is what's left.

## What it can hold

Settings saved in scenes that clips don't hold, for example:
- modulation routing (which source drives which parameter, and how much);
- parameter ranges;
- CV output settings;
- harmony walk settings;
- the MIDI CC and parameter input set-up.

It can't hold a lane's sound (that's the clips'), lock or freeze (Record Arm's), or wiring (the project's).

Only settings that differ from the project are stored. So "this scene turns up the LFO on the filter" is one line. Everything else is left to the project.

## Using it

- **Store:** "store scene N" saves what differs from the project now. It starts as a console command and a menu item. An APC40 gesture can come once it's proved useful.
- **Launch:** Scene Launch as now. At the section start, in the same bar:
  1. the previous scene's context goes back to the project;
  2. this scene's context is applied;
  3. this row's clips launch.
- **See it:** `scene info N` lists what a scene changes.
- **Clear:** "clear scene N".
- **Saved** with the project, one file per scene, like clips.

## What it means for modulation (08, step 2)

A scene that stores a changed modulation slot overrides that parameter's modulation while it plays. "Which parameters a scene overrides" is just "the ones you changed before storing", so no per-parameter "owned by scene" setting is needed yet.

---

## Your answers so far (2026-12-18)

- **A scene becomes one thing:** song section + context + row of clips. The snapshot slots are retired, and their job moves into scenes. The APC Mini keeps editing progressions (the sections' chords) as now.
- **Tempo in this slice.** Time signature is already per section (`ENABLE_TIME_SIGNATURE` is on), so a scene has it for free. Tempo would sit beside it as a section setting, with "leave as is" as an option.
- **Explicit store, with Shift + Scene Launch** (like Shift + pad for clips). "Section only, clips carry on" then needs a new gesture. A Scene Launch button **pulses** when its scene has unstored changes, like clip pads.
- **What a scene holds:** "what differs from the project" to start with; hand-picking settings may come later for finer control.
- **Revert or keep, your choice:** globally, per scene, and on the fly when changing scenes ("back to the project" or "keep its changes", default back). **Clash:** Shift + Scene Launch already means "section only, clips carry on", so the live gesture needs to be something else. The menu setting comes first.

## Built so far: modulation only (2026-12-18, not tried on the hardware yet)

- **Store:** Shift + Scene Launch. **Clear:** hold Clip Stop + Scene Launch.
- **Section only** moved to hold Stop All Clips + Scene Launch.
- **A scene starts:** modulation goes back to the project's, then the scene's goes on top. With **Record** lit, the rest is kept.
- **Pulse:** the playing scene's button pulses while modulation differs from what's stored.
- **Saved** in `project<N>/modulation/`: the project's (`project.txt`) and each scene's (`scene<M>.txt`).
  - Modulation was never in `project.txt` before (it's scene-scope), so older projects start with "what's playing" as theirs.
- **Parameter ranges** are part of modulation (2026-12-30, not tried yet).
- **Console:** `scene info [N]`, `scene store N`, `scene clear N`.

## Open questions

### 1. Is "what differs from the project" the right way to choose?

The alternative is choosing settings by hand: a list in the menu of what the scene takes over. That's more control, but much more UI.

**You:** choosing by what differs from the project is simpler and requires less UI, but may not cover all use cases where the user wants fine-grained control over which settings a scene takes over.

### 2. When a scene ends, back to the project, or leave it?

- **Back to the project** (as above): each scene is self-contained, and launching scene 3 always sounds like scene 3.
- **Leave it:** a scene's changes stay until another scene changes the same setting. That's more like a sequence of edits, so the order you launch in matters.

I suggest "back to the project".

**You:**

I think user should be able to choose whether the scene reverts to the project context or leaves its changes in place; this could be something the user does live with a shifted Scene Launch gesture, a menu toggle, or a setting in the scene itself.

the user may want for each scene to be completely independent, with its own context and settings, so that launching a scene doesn't inadvertently alter the project context or other scenes; or they may want changes to accumulate across scenes, creating a sequence of edits that build on each other. they should be able to choose which behavior they prefer, either globally or per scene, and on the fly when they choose to change scenes.

### 3. Tempo and time signature

Neither is part of a scene yet. Tempo per scene ("the chorus is faster") is easy to add as a context setting. Time signature is harder, because the phrase timing depends on it.

**You:** tempo in this first slice, later, or never?

This slice.  Time signature i think should be possible, as the Song Sections already does this i think?

### 4. The old 16 snapshot slots

Once scene context works, the snapshot slots overlap with it. The APC Mini still uses them (save and load by column).

**You:** retire them once this works, keep them as "whole setup" saves, or change the APC Mini to store scene context instead?

Probably retire/migrate them to the replacement (which i think basically means merging song sections and snapshots together to become Scenes?).  

What APCMini ends up doing will depend on how we go forward; at the moment, the APCMini is the only way (outside of teh clunky on-screen UI) to set progressions, and we want to be able to keep that functionality intact.

### 5. Storing from the APC40

The console and menu come first.

**You:** any gesture in mind? For example, hold Clip Stop + Scene Launch (like deleting a clip), or Shift + Session + Scene Launch.

In what sense is this 'storing'?

**Answer:** it's like Shift + pad for a clip. While a scene plays, you change things, e.g. a modulation amount. "Store" copies what now differs from the project into that scene, so it comes back the next time you launch it. Until you store, the changes are just live tweaks, like an unstored clip.

The alternative is **no store step**: while scene N plays, every change goes straight into scene N, the way editing a section's chords on the APC Mini changes that section at once. That's simpler to use, but then you can't change the project itself while a scene plays, and every passing tweak becomes part of the scene.

I suggest an explicit store, matching clips. Saving would also ask about unstored scene changes, as it does for clips.

**You:** explicit store, or changes go straight into the playing scene?

ok, explicit store sound good.  shift+Scene Launch could be the gesture for storing the current scene's changes, that would make sense as we do somethign similar with the clips (Shift + pad to store a clip).

we should also do the same pulsing indication for the Scene Launch button when a scene has unstored changes, similar to how clips pulse when they have unsaved changes.