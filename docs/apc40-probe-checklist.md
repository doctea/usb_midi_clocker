# APC40 probe checklist

The protocol PDF leaves some LED and knob behaviour unclear. This checklist finds out what the hardware really does, in one sitting. Type each command into the serial console, look at the APC40, and note what you see on the **Saw:** line. Short notes are fine ("blinks fast", "nothing", "orange").

`apc help` lists all the probe commands.

## Before starting

1. Build and upload as usual, with the APC40 plugged into the Teensy.
2. `apc status` should say `connected=1`.
3. `apc hold on` stops Nexus6 redrawing the APC40's LEDs and rings while you test. `apc hold off` at the end gives control back.
4. `apc clear` turns everything off. Use it between tests whenever things get confusing.
5. **Avoid pressing APC40 buttons during the LED tests.** Some presses redraw LEDs.

Transport is **stopped** for tests 1–4, and **playing** for test 5.

---

## 1. Pads and Scene Launch: `apc pads`

What it sends:
- **Top row:** 8 solid colours (red, orange, yellow, green, cyan, blue, magenta, white).
- **Rows 2–4, columns 1–5:** red, plus a green effect at rates 1/24, 1/16, 1/8, 1/4 and 1/2 (left to right).
  - Row 2: flash once.
  - Row 3: pulse.
  - Row 4: blink.
- **Row 5, columns 1–5:** green blink at each rate, with **no** red sent first.
- **Scene Launch 1–5:** solid red / red + green flash / red + green pulse / red + green blink / green blink only.

Questions:
- a. Do the top-row colours look like their names?
  **Saw:**
  yes - altho not really 'white', is sort of more pale pink, so maybe's that all the hardware can do.
- b. Rows 2–4: does anything flash, pulse or blink **with the transport stopped**?
  **Saw:**
  Row 2 all start as one colour then fade to green.
  Row 3 pulses, at different rates.
  Row 4 blinks.
- c. Row 5: does a blink work without a primary colour? What colour is the "off" phase?
  **Saw:**
  Green blinks, "off" phase is..off?
- d. Do the Scene Launch buttons show colour and effects like the pads?
  **Saw:**
  Scene Launch buttons show the same colours and effects as the pads.

**SAW**: row 2,3,4,5, columns 6,7,8, do not light, show as OFF.  is that expected?
> Yes: rows 2–5 only use columns 1–5 (one per rate).

Results are summarised in `../my_libraries/apc40mkii/VERIFIED_BEHAVIOUR.md`.

## 2. Track strip buttons: `apc strip <button>`

Each command lights one button on all 8 tracks, with velocities 0, 1, 2, 3, 4, 5, 6 and 127 on tracks 1 to 8. Track 1 should always be off. Track 3 (velocity 2) is the one that might blink.

| Command | Button | Saw (tracks 1–8) |
|---|---|---|
| `apc strip rec` | Record Arm | 2,3,4,5,6,7,8 light up red, 1 does not at all.|
| `apc strip solo` | Solo | 2,3,4,5,6,7,8 light up blue, 1 does not at all.|
| `apc strip act` | Activator (number) | 2,3,4,5,6,7,8 light up orange, 1 does not at all.|
| `apc strip sel` | Track Select | 2,3,4,5,6,7,8 light up orange, 1 does not at all.|
| `apc strip stop` | Clip Stop | 2,4,5,6,7,8 light up solid orange. 3 flashes orange. 1 does not light all.|
| `apc strip ab` | A/B (expect off / yellow / orange…) | 1 does not light. 2 lights yellow. 3,4,5,6,7,8 light up orange. |

## 3. Other buttons: `apc buttons <velocity>`

This sets the device-section buttons 1–8, Master, Pan/Sends/User, Metronome, Play, Record, Session and Bank all at once.

- `apc buttons 1`: which light up? Does **Bank** have an LED?
  **Saw:** everything to the right of the "scene launch" column lights up, including bank.  also, 'master' button in the scene launch column lights up.
- `apc buttons 2`: does anything blink?
  **Saw:** no
- `apc buttons 0`: all off again?
  **Saw:** yes

## 4. Knob rings: `apc rings <device|track> <style>`

This sets a row of 8 rings to one style, with values from 0 (left knob) to 127 (right knob). Styles: 0 = off, 1 = single, 2 = volume, 3 = pan.

- `apc rings device 1`, then `2`, then `3`, then `0`. Does each match its name?
  **Saw:** seems good.  anything higher than 3 is same as 1.
- `apc rings track 2`. Same for the track knobs?
  **Saw:** yes.
- After `apc rings device 2`, **turn device knob 1** slightly. Does its ring carry on from where it was set (near zero), or jump?
  **Saw:** picks up where expected.
- Press a Device bank button (1–8), then come back. Do the rings keep the probe's values, or reset? (This may redraw; just note it.)
  **Saw:** rings keep the probe's values after switching banks.

## 5. Tempo sync: `apc clock on`

Start the transport playing, then `apc clock on`. This sends MIDI clock (and Start) to the APC40. Then run `apc pads` again.

- Rows 2–4: do the effects now move, and in time with the tempo?
  **Saw:** yes
- Did anything in test 1b change compared with no clock?
  **Saw:** no change compared with no clock.
- `apc strip stop`: does Clip Stop on track 3 blink in time?
  **Saw:** yes, it blinks in time.
- `apc clock off` when done.

## 6. Modes (optional, last): `apc mode <0|1|2>`

This resends the APC40's startup message in a different mode. Afterwards, re-plug the APC40 or restart Nexus6 to get back to normal.

- `apc mode 2`, then turn a device knob. Do the rings still follow your turning, or only what Nexus6 sends?
  **Saw:**
- `apc mode 0`. Does Track Select now light by itself when pressed, and do the device knobs send on different channels per track (visible in the debug output)?
  **Saw:**

## Finishing

- `apc clear`, then `apc hold off`.
- Save this file with your notes. I'll turn them into a short "verified behaviour" note in the APC40 library.
