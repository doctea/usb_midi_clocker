# Notes and plans for future improvements

## Saveloadlib serialisation and recall

We could consider using more efficient serialization formats: I imagine that we could significantly reduce raw file sizes and improve read/write performance by doing something simple like making a hash table of keys/parts of paths that is saved in the file header, and then replacing the full paths in the rest of the file with references to the hash table.
This would allow us to avoid repeatedly storing long strings and could speed up both saving and loading, especially for large files with many repeated paths.  Maybe even switching to a JSON style format would reduce the raw string overhead and could make the files easier to work with, although we must consider the trade-offs in terms of parsing performance, RAM use, and complexity.

Keeping the format human-readable and easy to debug is important, so we should balance efficiency improvements with maintainability. We could, for instance, use a compact representation internally while still providing a way to export or view the data in a more readable form for debugging and verification purposes.

## Foundling console debug

We could implement a console command system that can be shared between projects and subsystems, allowing a unified way to add console commands, and have those commands handle arguments in a simpler and cleaner manner.

We would not want to compromise RAM and performance for the sake of adding a more complex console system. Therefore, any implementation should be lightweight, efficient, and carefully designed to minimize overhead while still providing the desired functionality and making it straightforward to use and extend.

## Flash message improvements

When we flash bank knob positions on lane/bank switch, we could show the current value of each knob using a visual representation, such as a bar under each knob label, indicating the knob's position within its range. This would provide immediate visual feedback to the user about the current state of each knob, making it easier to understand and adjust settings quickly, while taking up little space.

## Session improvements

If there is no dedicated Session settings page, we could consider creating one that consolidates all session-related controls and settings in a single location. This would make it easier for users to access and manage session parameters without having to navigate through multiple pages, improving the overall user experience and workflow efficiency.

**Done** (b88e483; repeated presses cycle through the bank's pages, then back; Shift + Session goes straight back): However, thinking that having something like the Session button taking the user directly to the current lane or bank's page would improve navigation and make it quicker for users to access the relevant controls without having to manually locate the page each time.  Pressing Session while already on that should probably quickjump back to the previous page.

**Done** (b88e483): Changing lanes should probably open the same bank up that was previously open within that lane, maintaining the user's context and reducing the need to manually reselect the bank after switching lanes.

We should definitely look into whether we can make the device knob popup display larger and more readable, providing better visual feedback for the user when switching lanes/banks.

# FIXES

- Turning knobs for modulation/euclidian etc doesn't update immediately if clock isn't running... maybe we should continue updating the values and feedback when the clock is stopped, so that users get immediate visual feedback regardless of the clock state.

- Drum Output controls say "already on this page" when quickjump attempted; should instead jump to the relevant Drum Output page or section, ensuring that the user is taken directly to the appropriate controls rather than being blocked by the "already on this page" message; or maybe we should jump back to the pattern page that has that drum output as its target, providing a more intuitive navigation experience, altho this is potentially problematic since multiple patterns could point at a single output

# Knob improvements

- Step controls (eg Turing Machine) should have a detent around where the phrase length is, and maybe multiples of that too, to make it easier to lock in specific step positions accurately.

- Knobs should provide visual feedback when they are at key positions, such as the start or end of their range, or at commonly used values, to help users quickly identify important settings without having to look closely at the exact value.


# Project Management / scenes

- Reset all settings to baseline when changing project/scene etc?  So that users start with a clean slate and avoid unintended carryover of settings from previous projects or scenes.  (Possibly make this optional or configurable to suit different user workflows)
  - **Half built (2026-12-18):** the baseline is captured at boot, before the first project loads: every setting but the SYSTEM ones, as text in PSRAM (`capture_project_baseline()`, src/project.cpp). "New empty song" uses it. **Not yet:** applying it before every project load. That would add a few ms to the switch at the next phrase, so try it and time it. "Saving only differences" needs it too. Now planned: [rescue/10-next-steps.md](rescue/10-next-steps.md), step 3.
- Queued project switching: make able to switch on phrases, so that the transition occurs seamlessly at the start of the next phrase rather than immediately, allowing for more precise timing and avoiding abrupt changes during playback.
  - **Built, not yet tried (2026-12-18):** Load confirm has Now / At next phrase / Cancel; console `load proj N next` and `load proj cancel`. Queuing reads project.txt, the slots and the clips ahead; the switch happens on the phrase's last tick (`PROJECT_SWITCH_TICKS_EARLY`) and the log says how far before the downbeat it finished. If the transport is stopped, it loads straight away.
- Consider adding a visual indicator for queued project switches, so that users can easily see which project will be activated next and plan their workflow accordingly.
- Maybe do a blend/transition between the current project and the queued project, so that changes occur more smoothly rather than abruptly, enhancing the user experience during project switches.
- UX for cherry-picking settings or parameters between projects/scenes, ensuring that users can easily transfer desired configurations without disrupting their workflow.
  - A first step exists (2026-12-18): the console command `import proj N [clips]` copies another project's settings, and optionally its clips, into the loaded project.

## Project management: still to do (2026-12-18)

**One "Save" list in place of the two save items.** When closed it shows one line, the loaded project. When open:
```
Save                    8 velvet-glacier
  Save 8 velvet-glacier
  Save as new song      → 12
  Save copy             → 12 velvet-glacier 2
  New empty song        → 12
```
Every choice asks about tweaks not yet stored in pads, as the save items do now.
- **Save copy:** new number, name "velvet-glacier 2", and "Copy of 8" kept as a second line of name.txt and shown in the detail line.
- **New empty song:** startup settings, no clips, lowest free number, new name. Needs the reset-to-baseline above.

**Load reports for project loads.** Snapshot loads count skipped and failed settings and list them in `loadreport`. Project loads don't yet. Routing lines repeat, so counting needs care.

**Modulation saved with the project.** Opt-in scope defines in the `parameters` library (`PARAMETERS_SCOPE_MODULATION`, `_VALUE`, `_RANGE`, `_ENVELOPE`). The defaults stay as they are today, so Microlidian and Compulidian don't change, and Nexus6 adds PROJECT. Modulation routing and ranges never go in clips.
**You:** is that layout OK?

## Saving only differences, without old songs changing (idea, 2026-12-18)

Saving only the settings that differ from the defaults would make files smaller and loads quicker. The risk: if a firmware update changes a default, every old song that relied on it sounds different, because its file never wrote that value down.

**Your idea:** keep a record of each firmware's defaults.
1. At boot, before any project loads, write the defaults to a file named by their hash, in its own folder (eg `defaults/3fa9c1d2.txt`). Skip it if that file already exists.
2. Each project file records the defaults hash it was saved with.
3. On load, if the project's hash differs from this boot's, load that old defaults file first, then the project. The song gets the defaults it was made with.
4. A setting to ignore the hashes completely.
5. Better: a hash for each trunk (Conductor, each behaviour, routing…) instead of one for the whole tree. Only the trunks that changed need the old defaults, and a lost or damaged defaults file only affects its own trunk.

**My thoughts:**
- It fits well. With difference files, the old defaults file is exactly what's needed to read an old song correctly. A complete file doesn't need it, because it already records every value.
- Per-trunk hashes are worth it. Most firmware changes touch one behaviour, so most trunks keep their hash and load as normal.
- Settings added since the song was saved still get today's default. That's unavoidable, and usually what you'd want.
- Settings removed or renamed since then are skipped, as stale lines are now.
- It can't help when a setting keeps its name but changes meaning (eg a new scale). That's the same as today.
- Cost: one small file on the SD card for each firmware build whose defaults changed, and one extra file read when loading an old song. Re-saving the song brings it up to date.
- A cheap hash (eg 32-bit FNV-1a) of each trunk's lines, as they'd be written, is enough. The tree's order is fixed, so the same defaults always give the same hash.
- Load order: reset to this boot's baseline (in RAM), then the old defaults for any trunks that changed, then the song's differences.
- Order of work: reset-to-baseline first, then defaults files and hashes, then saving differences.

**You:** should saving only differences cover project files too, or only clips and scenes at first? Clips are the most numerous, and the hashing would matter less there if clips only ever differ from their project.

## Retriggering notes when the harmony changes (idea, 2026-12-18)

When modulation changes the chord, the Progression stops its notes and starts the new ones in the same instant. A mono synth like the Neutron hears that as legato. A CV-gate output may not retrigger at all, because the gate never drops.

There are two separate choices here:

- **How it should sound: legato or retrigger.** This is a musical choice, so it belongs with the source or the clip (the Progression, an arp…).
- **What the device needs to retrigger: a short gap.** This depends on the device, so it belongs with the target or the connection. For example, "minimum gap before a new note: 0 ms / 5 ms / 1 tick". A CV-gate output would get a gap by default.

Done (2026-12-18): the ChordPlayer's "Retrigger held notes" setting. When it's off, notes in both chords keep playing, including the bass and topline. It's on the Progression's menu, off by default there.

Not done yet for the CV input: it sends a note-off for a pitch change as a separate step before the new note-on, and the same note-off path is used to stop all notes, so it would need to tell those apart.

Why it isn't simple yet:
- A gap means sending the note-on later. Nothing currently schedules a delayed note-on, so each target would need a small queue, which has to be cleared on stop, panic and routing changes.
- The MIDI matrix records each note when it's sent. A delayed note has to be recorded in a way that its note-off still matches, even if the note-off comes before the delayed note-on has been sent.

**You:** legato/retrigger on the clip or the source, and the gap on the connection or the device?


----

Misc

apc40 metronome button - flash along with tempo?
apc40 tap tempo

hold lane select - expand lane, so eg all the individual euclidian patterns get their own temporary lane, and can be edited independently? so e.g. locking and muting of specific channels...


add the flexiarp output options to the knob banks

----

## Skulpt

Connect with USB instead; can we probe it for its values/get updates on the changed values?  So that we can more reliably not overwrite the existing panel settings?