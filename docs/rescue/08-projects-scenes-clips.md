# Projects, scenes and clips: who owns what (decided 2026-12-17)

This note covers what a project, a scene row and a clip each save, and how snapshots and modulation fit in. The project and clip parts are built, and so is modulation per scene; the rest is design only. Open questions have a **You:** line.

---

## Decided

### Melodies belong to clips

- A clip already holds the lane's notes (Turing) and variation (Euclidean). To keep a melody, store it in a pad.
- **The project doesn't save Turing's notes or freeze.** Clips are saved with the project, so that's where melodies live.

### Loading a project = row 1 is launched

Clips are the source of truth for a lane's sound. The project is the fallback.

- After a load, it's **as if row 1's Scene Launch had just been pressed**. Every lane with a clip in row 1 plays it, and its pad is green.
- Lanes with no clip in row 1 keep the settings saved in the project.
- A project with no clips at all works as now: row 1 is filled with the starting state.
- **Later:** a "load but don't play" option.

### Snapshots become a scene's context

- The 16 snapshot slots become the **context of a scene row**: key, tempo, and maybe modulation (see below).
- Launching a scene row would launch its clips **and** apply its context.
- Until that's built, snapshots stay as they are.

### Modulation: two kinds

Today both kinds use the same modulation slots:
- **Controller mappings**, e.g. "fader 3 → density group 1". These are your hands on the instrument. They belong to the **project**, so a fader never changes meaning in the middle of a jam.
- **Modulation patches**, e.g. "LFO → cutoff". These are part of the music, so they can belong to a **scene**, and later maybe a **clip**.

### Modulation, step by step

1. **Now:** all modulation is saved with the project. Clips never carry it. The project-management session is doing this, opt-in for Nexus6 in the parameters library.
2. **When scenes get their context:** a scene can override modulation for the parameters you choose. Anything it doesn't set falls back to the project.
3. **Later, only if needed:** a clip can override too. Then it falls back from clip, to scene, to project.

Each layer only saves the parameters it overrides, which is how files already work: a file only holds the lines it has.

**The full fallback (2026-12-17):** clip → scene → project → **system**. The system layer is for mappings you want in every project, e.g. a fader that is always master density.

---

## Open questions

### Tweaks made after row 1 launches

Example: EucDrums' row 1 pad holds density 50%. You load, turn density to 80% (the pad pulses), and Save all. The project file now says 80%, but the pad still says 50%. Next load:

- **A. Start from the top:** row 1 really launches, so density is 50%. Your 80% is gone unless you'd stored it in the pad (Shift + pad).
- **B. Come back as saved:** density is 80%, and row 1's pad is green and pulsing ("playing, but changed"). Pressing the pad takes you to 50%.

**Your lean (2026-12-17): A. Clips are the source of truth** for a lane's sound. The project is the fallback for lanes with no clip in row 1. This is the same clip → scene → project → system chain as modulation.

So unstored tweaks would be lost on reload. Ways to soften that:
- **Warn on save:** "Save all" flashes "2 lanes have unstored tweaks" (the pulsing pads), and still saves.
- **Store on save:** "Save all" also stores each pulsing lane into its playing pad. Nothing is lost, but it overwrites clips without asking.

**Decided (2026-12-17): warn, then store if you confirm.** "Save all" says how many lanes have unstored tweaks and asks whether to store them into their playing pads before saving.

Written 2026-12-17, built:
- Loading a project launches row 1 (Session side).
- Console: `clips unstored` lists the tweaked lanes; `clips keep` stores them.
- The confirmation in "Save all" belongs to the project-management work.

### How to tell the two kinds of modulation apart

The code can't tell a controller mapping from a modulation patch yet. Two ways:
- **By source:** a mapping from a fader or knob counts as a controller mapping. Anything else (LFO, envelope, MIDI input) counts as a patch.
- **Per parameter (your lean, not certain):** each parameter has a setting "my modulation belongs to: system / project / scene / clip".

Per parameter is more flexible. The cost: a parameter's mappings all move together, so a fader mapping and an LFO on the same parameter can't belong to different layers.

**You:** per parameter, by source, or decide when we get to step 2?
