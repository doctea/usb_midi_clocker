# BeatStep: plan for the patched firmware

What to tidy, fix and show, now that the BeatStep tells us its state.

Protocol details are in [BEATSTEP_PATCHED_FIRMWARE.md](BEATSTEP_PATCHED_FIRMWARE.md). Questions for you have a **You:** line.

---

## Decided (2026-12-10)

- **The BeatStep owns its pattern.** Nexus6 shows it and doesn't edit it.
- **Tidy-ups and fixes first.** Nothing that changes how the BeatStep is expected to work.
- **Show the pattern and notes** on screen, as one row of 16.
- **Show the detected firmware version** on screen.
- **Quantise** gets Off / Bar / Phrase.
- **Not now:** editing from Nexus6, a pattern library or fills, modulation targets, a Session lane. They're under "Parked" at the end.

## Where things stand

- **Firmware:** v4 is on the hardware. v5 and v6 are built but not yet tried on hardware.
  - v5 makes a length or step-size change restart cleanly on the next clock.
  - v6 reports the playhead, the loaded memory, playing/stopped and the clock source, and lets the host move the playhead.
  - The v6 file is `__files_from_claude/BeatStep_1_2_0_3_v6.led` in the firmware repo. It isn't in `firmware/` yet.
- **Protocol doc:** the copy in this repo now matches the firmware repo's v6 one, apart from its notes about the host patch, which were out of date.
- **Host patch:** applied, not committed. It gives us the handshake and heartbeat, a mirror of the 16 notes, 16 on/offs and 12 settings, and sending over channel 16 when synced.
- **Left over:** `behaviour_beatstep.h.orig` and `.rej` were patch leftovers, now deleted. Both rejected hunks were already in the file by hand.

---

## Steps

Each step is small, and you try it on the hardware before the next one.

### 1. See what the BeatStep is telling us

**Status:** done, not yet built.

- **Pattern display** on the BeatStep page, under "Beatstep harmony". Read-only.
  - One row of 16 boxes: green = on, outline = off.
  - Steps past the pattern length are dimmed.
  - Each step's note name is underneath.
  - On stock firmware, or before the handshake, it says "No pattern" and why.
- **Firmware version:** the "Firmware link" row now reads e.g. "Patched v4, synced".
- **Console:**
  - `beatstep`: connection, link and version, every setting as a raw value, and the 16 steps with their notes and on/off;
  - `beatstep resync`: start the handshake again.
- The link's debug messages now use the Foundling serial wrappers.

Where the code is:
- display: `include/mymenu/menu_beatstep_pattern.h`;
- console: `print_console_help()` and `execute_console_command()` on the BeatStep behaviour (`behaviour_beatstep.cpp`), called from `debug_console.h`. Other behaviours could offer commands the same way later.
- `queue.h` gained `#pragma once`, because `main.cpp` now reaches it twice.

**Things to check on the hardware:**
- The row and the note names are readable. The octave is dropped if the full name doesn't fit under its box.
- Turning an encoder in SEQ mode changes that step's note on screen.
- Recalling a memory on the BeatStep updates all 16.
- Does changing **direction** restart the pattern? The older notes say yes; the v5 notes and the firmware source say only length and step size do.
- Do **transpose** and **scale** change the notes shown, or only what is played?

### 2. Tidy-ups and fixes

**Status:** done, not yet built.

**Gone:**
- the request queue and all polling of the BeatStep;
- the sacrificial Transpose request;
- auto-fetch, with its "Auto-fetch" and "Request everything" menu rows;
- reading values out of SysEx replies;
- unused variables and commented-out code (the ext-sync attempt, the mock sequencer, two old classes);
- the `.orig` and `.rej` files.

**Fixed:**
- **A BeatStep edit cancels a queued change.** If you queue a length change and then change the length on the BeatStep, the BeatStep's value stays. Before, the queued change was still sent at the phrase end.
- **A lost heartbeat no longer ends as "Stock".** Once a BeatStep has answered, it is probed every 2 seconds until it answers again. Unplugging it starts afresh.
- **Memory numbers:** the SysEx path now recalls memories 1–16, like the patched path. This only changes stock firmware. `send_preset_save` got the same fix, but nothing calls it.
- **Swing and gate:** a value outside the firmware's range is ignored, instead of being clamped (swing) or sent anyway (gate). 0 means "not reported yet".
- **The dead "Transpose" saved setting is gone.** Old projects still load; that line is skipped.
- **`ENABLE_BEATSTEP_SYSEX` off** should build again: the SysEx-only menu rows and handlers are guarded. I couldn't try this.

**Stock firmware** is now "send but don't read": clock, notes, settings and memory recall still go out, nothing is read back, and the link row says "Stock fw, no readback".

**What you might notice:**
- An old project that saved Swing as 0 (never read from the BeatStep) used to reset swing to 50% when loaded. Now it leaves swing alone. Same for gate.
- A saved scene no longer has a `Transpose` line.

**Things to check on the hardware:**
- The six settings still work from the menu, with Quantise on and off.
- A scene load still sends its saved Length, Step Size, Direction, Swing, Gate and Legato.
- Auto-advance still changes pattern each phrase.
- Queue a length change, then change the length on the BeatStep before the phrase ends: "Queued status" goes back to nothing queued.
- If you can make the heartbeat fail (I don't know an easy way), the link row should go to "Probing..." and come back by itself.

### 3. Firmware v6: where it is playing

**Status:** done, not yet built. With v4 or v5 none of this shows, and nothing else changes.

- **Playhead bar:** a white bar under the step the BeatStep has reached.
- **Sounding step:** playing forwards, that step's box also turns white (a white outline if the step is off).
- **Title:** "Pattern: memory 5", with ", stopped" and ", internal clock" added when they apply.
- **Console:** `beatstep` also prints memory, playing, clock source and playhead. `beatstep jump <step 1-16>` moves the playhead, for trying the firmware. Nothing else in Nexus6 moves it.

**Why only forwards (before v8):** the firmware reports where it is *in time*, counting up from the start. Playing in reverse, alternating or random, it sounds a different step from the one it counts. With firmware v8 the BeatStep also reports the step that sounds (CC 69), and the white box follows it in every direction. With v6 and v7, only the bar is shown in those directions.

**Things to check on the hardware (after flashing v6):**
- The link row reads "Patched v6, synced".
- The bar and the white box follow the pattern, including after a length change.
- Reverse, Alt and Random: which step sounds, compared with where the bar is? If it's a simple rule (e.g. reverse = counted from the end), tell me and those can light the right box too.
- Recalling a memory on the BeatStep, and auto-advance, both change the memory in the title.
- Stop and start the clock: ", stopped" comes and goes, and the first step shows straight away.
- Press Ext Sync on the BeatStep: ", internal clock" appears.
- `beatstep jump 5` while playing: step 5 starts on the next clock.
- Auto-advance still works. v6 recalls memories by a different route inside the firmware.

### 4. Quantise: Off / Bar / Phrase

**Status:** next. Not started.

- Replaces the on/off Quantise toggle. Applies to length, step size and direction, as now.
- The "Queued status" row stays.
- Old projects: on becomes Phrase, off becomes Off.

**To check on the hardware first (v5):** queued changes are sent during the last tick of the phrase, before that tick's clock goes out. v5 restarts on the next clock it sees. So the restart may land one clock (1/24 of a beat) before the phrase starts, rather than exactly on it. If it does, the fix is to send a tick later.

---

## Problems that were in the code

| # | What | Effect | Fixed in |
|---|---|---|---|
| 1 | "Step Size" polled Direction (`sysex_parameters[]`) | Stock firmware only: polling wrote direction into step size. | 2 (polling gone) |
| 2 | `setAutoFetch()` always set `true` | Auto-fetch couldn't be turned off again. | 2 (auto-fetch gone) |
| 3 | A report from the BeatStep didn't clear the queued flags | A queued change was still sent at the phrase end, with the BeatStep's own value. | 2 |
| 4 | After a lost heartbeat, 5 failed probes meant "Stock" until USB reconnect | The BeatStep kept notifying, and we ignored it. | 2 |
| 5 | Memory numbers differed by path: patched recalled memory n+1, SysEx recalled n (0 is the special slot) | Auto-advance played different memories on patched and stock firmware. | 2 |
| 6 | "Transpose" was a saved setting with no variable and no setter | Saved 0, loaded nothing. | 2 |
| 7 | `setGate()` allowed 0–0x63 but the firmware only takes 0x32–0x63; swing was clamped | A never-read 0 was sent, or turned into 50%. | 2 |
| 8 | The menu code used SysEx-only members without `#ifdef ENABLE_BEATSTEP_SYSEX` | Turning the flag off broke the build. | 2 (untried) |
| 9 | The new link code used `Serial.printf` directly | Not the Foundling wrappers. | 1 |

**Known and left alone:** settings are only sent when a device is there, and the BeatStep's first report then overwrites them. So a project's saved Length etc. loses to whatever the BeatStep has, if the project loads before the BeatStep connects. That matches "the BeatStep owns its pattern", so it stays.

---

## Parked

Not planned. Here so they aren't lost.

**Host side:**
- Edit steps from the menu; pattern tools (reverse, shift, randomise, Euclidean fill). Rotate is on the BeatStep from patch v9.
- Rotation and window start as modulation targets (patch v9). Neither restarts the pattern, so they suit modulation.
- Length and step size as modulation targets (patch v10, phase lock). They no longer knock the pattern out of phase.
- Keep patterns in the project; a pattern library.
- The BeatStep as a Session lane: clips, mute, and a knob page (its 8 settings fit one page exactly).
- Swing, gate and transpose as modulation targets.
- Use the v6 playhead jump: re-align the pattern to the bar without Stop/Start, or play steps out of order.
- Fills (double-time or reversed for the last bar), pattern chains, step record, following the project's key.
- A console command that asks for the bulk dump and compares it with the mirror.

**Firmware wishes:** all four from the first list are in v6 (playhead report, playhead jump, loaded memory, running and sync state). The sounding step is in v8 (CC 69). More ideas are in the firmware repo's `docs/IDEAS.md`.
