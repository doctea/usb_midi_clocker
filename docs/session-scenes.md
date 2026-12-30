# Scenes

A scene is a song section, plus that row of clips. Scene Launch N queues
section N, and it starts when the current phrase ends. As it starts, every
lane with a clip in row N launches it; lanes with an empty slot carry on.
Holding Stop All Clips + Scene Launch changes the section only.

## On the APC40

- **Scene Launch 1–5:** queue the section on that button, with its row of
  clips; they start at the end of the phrase. Tap it again while it's queued
  to cancel (the clips too).
- **Hold Stop All Clips + Scene Launch:** queue the section only. Clips carry on.
- **Shift + Scene Launch:** store the scene's modulation; **hold Clip Stop +
  Scene Launch** clears it. See the [cheat-sheet](cheat-sheet.md).
- **Hold Scene Launch** (about half a second): it starts at the end of the
  current 2-phrase cycle instead. This also works on a section that's
  already queued.
- The screen flashes "Chorus 1 queued", "... queued, 2-phrase cycle",
  "... cancelled", and "... playing" when it starts.
- **Bank Select ▲ / ▼:** scroll the buttons up or down one section. The
  screen flashes which sections they now show, e.g. "Sections 3-7".
- **Lights:**
  - green = playing now;
  - blinking green = queued, starts at the end of the phrase;
  - slow blinking green = queued for the end of the 2-phrase cycle;
  - dark grey = another section you can choose;
  - off = no section on that button.

## Elsewhere

- **Progression menu:** "Queued phrase" queues the section only, like
  Stop All Clips + Scene Launch.
- **Console:**
  - `scene`: list the sections, with which is playing and which is queued;
  - `scene <1-10>`: like pressing Scene Launch; `scene <1-10> 2` for the
    2-phrase cycle; add `only` for the section without its clips;
  - `scene cancel`: cancel the queued one.

## For developers

- What a Scene Launch press, hold and release do:
  `include/session/launch_button.h` (shared with the clip pads), tested by
  `test/native/launch_button_test.cpp`. The arranger's
  `queue_phrase_section(section, phrase_cycle)` (midihelpers) does the
  waiting: the section starts on a phrase number that's a multiple of the
  cycle.
- The rules live in `include/session/session_scenes.h`: `scene_press()`,
  `scene_queue()`, `scene_cancel()`, `scene_current()`, `scene_queued()`,
  and `scene_led()` for what a light should show.
- The APC40 only turns presses into those calls and draws `scene_led()`
  (`behaviour_apc40mkii.h`).
- Clips: `scene_launch()` calls `SessionClips::launch_row()`, which queues
  each lane's clip to wait for the scene. `SessionClips::loop()` launches them
  on the bar `scene_starts_next_bar()` says the section starts (the same test
  as the arranger's, a tick early). If the scene is cancelled or replaced
  some other way, they're dropped.
- Console: `include/session/session_scenes_console.h`.
