# Next steps (2026-12-27)

One step at a time: you try each one on the hardware before the next starts. Questions for you have a **You:** line.

## Where we are

- **Working for you today:** loading, saving, Acid slides.
- **Found today:** loading a project doesn't clear the previous one's settings, so they leak into it.

## Why settings leak

Loading only changes what the project's files mention. Anything else stays as it was. There are two causes:

1. **The file is missing a setting**, e.g. it was saved before that setting existed.
2. **Some settings are never saved with a project at all**, only in the old snapshot slots, so they're also lost at power off. The CV outputs' settings were like this (fixed in step 2a). Parameter ranges were too (fixed in step 2b).

The fix is to reset everything before each load. But resetting would also wipe the second kind on every load, so those have to be saved first. That's why step 2 comes before step 3.

---

## The rule for saving (agreed 2026-12-27)

**Saving writes the project underneath, never what a scene or clip is putting on top.** So it doesn't matter which scene is playing when you save.

| Setting | Belongs to | Can be overridden by |
|---|---|---|
| A lane's sound | project | the playing clip |
| Modulation | project | the playing scene |
| CV outputs, routing, everything else | project | nothing, for now |

---

## Step 1. Restore, backup and clear (restore and clear work, 2026-12-30)

**Saving over a project now keeps the version it replaced**, in a `previous` folder inside the project. `restore project` swaps the two, so doing it twice undoes it. Only the last version is kept, so **two saves in a row lose the older one**.

`backup project` copies the project's files, as last saved, to a new number named "… bak". `clear project` puts what's playing back to startup, without touching the SD card.

- [x] Use a project you don't mind losing. Save, change a few things and a clip, save again, then `restore project`. The first version is back, clips too.
- [ ] `restore project` again: the second version is back.
- [ ] Look at the time after "Previous version … kept" when saving: that's what this adds.
- [ ] `backup project`. The copy is in the project list, and loads with its clips.
- [ ] Load a project, change plenty of settings, then load another. Note something that leaks.
- [x] `clear project`, then `load proj N` for that second project. **The leak should be gone.**
- [ ] Load the first project again: it's all still there.

**Don't save straight after `clear project`**: that would replace the loaded project with an empty one.

Also new: `scene clear all` makes every scene forget its modulation.

## Step 2. Make saving follow the rule

**2a. Works (2026-12-30):**
- **Lanes playing a clip** save the sound from before the clip launched (what Clip Stop goes back to). To make a clip's sound the project's instead, press Shift + Clip Stop (let go), then save.
- **CV output settings** (Slew, Slew Rate, note limits, gate, which outputs Auto uses) are saved with the project. Save old projects once to add them.
- **`diff project`** shows what your last save changed.

To try:
- [x] Row 1 is usually filled in already. Tweak one lane so it sounds clearly different, and store it in its empty row 3 pad. Leave Record off.
- [x] Launch scene 1, wait for it to go green, save. Launch scene 3, wait for it to go green, save. `diff project`: no lane settings differed. Only the chord playing at the time did (`chord_degree`, `Global chord degree`, `Held chord degree`), and `project_id`, which loading ignores.
- [ ] Optional, afterwards: repeat with that lane's row 1 pad deleted (hold Clip Stop + pad).
- [ ] Load the project again, then press that lane's Clip Stop: at the bar it goes back to the project's own sound, not row 3's.
- [x] Set Slew to Leg, save, power cycle: it's still Leg.

**2b. Works (2026-12-31), except one check left below:**
- **Parameter ranges go wherever modulation goes:** saved with the project, stored in a scene, put back when the scene ends, and they make the scene's button pulse. Save old projects once to add them.
- **Record lit:** saving no longer puts an earlier scene's modulation into the project.
- **The playing chord** isn't saved. It still is if you've locked the chord, turned the Arranger off, or the song has no chords in it.

To try:
- [x] Set a parameter's range, save, change it, load the project: the range you saved is back.
- [ ] With Record off, launch scene 2 and change a range. The button pulses. Shift + Scene Launch 2, launch scene 1: the old range is back. Launch scene 2: the new one is back.
- [x] Save in scene 1. Light Record, launch scene 2, then scene 1 again, and save. `diff project` shows no modulation or range from scene 2.
- [x] Save twice while different chords play. `diff project` shows no chord lines. (The first save after this update shows them going, once.)
- [x] **Scene change time:** 22-23 ms with 1092 settings, down from 60-66 ms. Not noticeable: notes and clock run from an interrupt, so they carry on meanwhile. Loading took 130 ms for modulation: to look at in step 3.

**2c. Written, not tried on the hardware yet:**
- **Saving asks once about unstored tweaks** (lanes playing a clip, and modulation): keep them in the playing clips and scene, keep them in the project, or save without them. The menu, `save all`, `save new` and `save proj N` all ask.
- **Relaunching the playing scene resets its modulation**, as relaunching a clip does. With Record lit, it's kept.

- [ ] Record off: change some modulation, then launch the scene that's already playing. At the phrase, the change is undone.
- [ ] The same with Record lit: the change stays.
- [ ] With no tweaks, Save everything only asks Yes / Cancel.
- [ ] Tweak a lane playing a clip, and some modulation. Save everything, "Keep in clips/scene". Load the project and launch that scene: both are back.
- [ ] Tweak again, "Save without them", and load: both tweaks are gone.
- [ ] Change modulation the scene doesn't store, "Keep in project", and load: it's there in every scene.

**Still to do in 2c:**
- Any other settings still only in snapshots, except parameters' live values.

## Step 3. Reset before every load

Same reset as `clear project`, done by every load, including "At next phrase". System settings aren't touched. **Import** won't reset, because it's meant to add to what you have.

"At next phrase" has to finish before the downbeat, so we'll check the time it prints.

## Step 4. A smaller Project page

Two rows in place of the current, save and new song blocks:
```
18 quiet-forest *
Load | Save | New | Clear
```
- `*` means there are unstored tweaks.
- **Save:** Save / Save as new song / Backup / Restore previous.
- **Clear:** Modulation / Scenes' modulation / MIDI matrix / Chords and song / Clips / CV outputs / Everything. Each asks first, and puts that part back to its power-on state. The MIDI matrix gets its power-on connections back. Nothing on the card changes until you save.

## Step 5. Record = "my tweaks carry on"

- **Lit:** your own modulation tweaks follow you into the next scene. The old scene's modulation still leaves with it. (Today it stays too.)
- **Off:** modulation resets, as now.
- Pressing it says on screen which one you're in.

## Step 6. Finish scenes

Tempo per scene, with "leave as is" as a choice. After that: merging the 16 snapshot slots into scenes. That needs a short design first, because the APC Mini uses them.

---

## Still to try (from 18 December)

- [ ] Shift + Scene Launch stores a scene's modulation; launching another scene and coming back restores it.
- [ ] Hold Clip Stop + Scene Launch clears it.
- [ ] The playing scene's button pulses after a modulation change.
- [ ] The same scene changes with Record lit.
- [ ] Load, "At next phrase", while playing.
- [ ] New empty song.
