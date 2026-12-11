# Scenes

A scene is a song section. Scene Launch N queues section N, and it starts
when the current phrase ends. (Later, Scene Launch will also launch that row
of clips; see [rescue/05-session-v1.md](rescue/05-session-v1.md).)

## On the APC40

- **Scene Launch 1–5:** queue the section on that button; it starts at the
  end of the phrase. Tap it again while it's queued to cancel.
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

- **Progression menu:** "Queued phrase" does the same as Scene Launch.
- **Console:**
  - `scene`: list the sections, with which is playing and which is queued;
  - `scene <1-10>`: like pressing Scene Launch; `scene <1-10> 2` for the
    2-phrase cycle;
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
- Console: `include/session/session_scenes_console.h`.
