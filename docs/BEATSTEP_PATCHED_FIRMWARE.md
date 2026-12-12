# Patched BeatStep firmware: context for usb_midi_clocker work

Background for working on `behaviour_beatstep.h/.cpp` against the patched
Arturia BeatStep (original model) firmware. The firmware side is finished and
installed (v4 flashed and working; v5 and v6 built); this note covers what the host can rely on.

## What was wrong with stock firmware 1.2.0.3

The BeatStep's USB-MIDI receive code (inside the USB interrupt, at `0x0800A640`
in the app image) mishandled USB packets carrying several events:

- events after a SysEx end in the same packet were discarded (`[SysEx][F8]` lost the clock);
- after any single-byte event (e.g. `F8`) it lost alignment and corrupted the
  rest of the packet, so a following SysEx arrived without `F7` and the parser
  flushed its whole buffer, clocks included;
- packets containing Program Change / Channel Pressure / Poly AT were dropped whole.

Hosts (Teensy USBHost_t36 and PCs alike) routinely pack several events per
packet, so **SysEx traffic made clocks vanish and SysEx requests go missing**.
That's why the old code has the "first requested sysex parameter is often missed"
sacrificial Transpose request, `wait_before_changing`, and paused request queues.
**With patched firmware none of these workarounds are needed.** The fix is in
every patched build (v1–v4), and SysEx still works exactly as before.

## Firmware builds

| build | contents | CC 117 reply |
|---|---|---|
| v1 | receive fix only | none (no ch16 layer) |
| v2 | + channel-16 control + bulk dump | none |
| v3 | + change notifications + version query | 3 |
| v4 | + powers up in **EXT SYNC** mode (LED on, internal tempo timer off) | 4 |
| v5 | + clock-aligned pattern restart (fixes lost first note after step size / length change) | 5 |
| v6 | + playhead / memory / transport / sync reporting, playhead jump | 6 |
| v7 | + EXT SYNC LED stays on after the power-on LED animation | 7 |
| v8 | + reports the step that actually sounds (CC 69) | 8 |
| v9 | + rotate (SHIFT+CHAN+knob 4, CC 70/71) and window start (SHIFT+CHAN+knob 5, CC 72) | 9 |
| v10 | + phase-locked, quantised step size / length changes (SHIFT+CHAN+knobs 6/7, CC 73–76) | 10 |
| **v11 (latest)** | + no power-on LED animation (panel works at once), flash space freed, bar sync straight after Start fixed | 11 |

## Channel-16 protocol (v3/v4)

All on **MIDI channel 16** (USBHost_t36 channel number `16`). The BeatStep takes
ch16 CC/PC out of its normal MIDI stream, so they never cause thru/transpose
side effects. Notes on ch16 and everything on other channels behave as stock.

### Host → BeatStep

| message | effect | SysEx equivalent |
|---|---|---|
| CC 20–35 = n | step 1–16 note | `02 00 52 ss nn` |
| CC 36–51 = v | step 1–16 on (v>0) / off (v=0) | `02 00 53 ss vv` |
| CC 52+p = v | sequencer param p (raw SysEx value) | `02 00 50 pp vv` |
| CC 65 = n | (v6) move playhead to step n (0–15, wrapped to pattern length) | — |
| CC 70 = n | (v9) rotate to n steps right of home (wrapped to the pattern length); not echoed | — |
| CC 71 = v | (v9) rotate relative: 1–63 right by v, 65–127 left by 128−v | — |
| CC 72 = n | (v9) window start step 0–15; not echoed | — |
| CC 73 = n | (v10) change mode: 0 restart, 1 phase lock, 2 keep step | — |
| CC 74 = n | (v10) change timing: 0 end of step, 1 beat, 2 bar, 3 end of pattern, 4 = 4 bars, 5 = 8 bars | — |
| CC 75 (any) | (v10) bar sync: the next clock is the first beat of a bar | — |
| CC 117 (any) | version query → replies CC 117 = build number (3–11) | — |
| CC 118 ≥64 / <64 | change notifications on / off | — |
| CC 119 (any) | bulk SysEx dump (below) | — |
| PC 0–15 | recall memory 1–16 (v6: also updates the device's "current memory", as a panel recall does) | `05 01`…`05 10` |

Playhead jump details (v6):
- In EXT SYNC while running (host has sent Start), the jump lands **on the next
  clock**: that clock becomes the start of step n, like the first clock after a
  MIDI Start. Send it just before the clock where step n should begin.
- In internal sync it happens immediately. When stopped it's ignored.
- The currently sounding note gets its note-off first. On an odd step with swing
  > 50%, the step still sounds after its swing delay.
- If a step-size/length restart is pending on the same clock, the restart
  happens first, then the jump.

Sequencer params (p → CC), as firmware 1.2.0.3 actually handles them:

| p | CC | meaning / accepted values |
|---|---|---|
| 0 | 52 | sequencer channel (0–15, 0x41 = global) |
| 1 | 53 | **no-op in this firmware** (docs online call it seq channel, but it's ignored) |
| 2 | 54 | transpose (0x24–0x54, 0x3C = none) |
| 3 | 55 | scale (0–7) |
| 4 | 56 | direction/mode (0 fwd, 1 rev, 2 alt, 3 random) |
| 5 | 57 | step size (0–3 = 1/4, 1/8, 1/16, 1/32) |
| 6 | 58 | pattern length (1–16) |
| 7 | 59 | swing (0x32–0x4B) |
| 8 | 60 | gate (0x32–0x63) |
| 9 | 61 | legato (0 off, 1 on, 2 reset) |
| 10/11 | 62/63 | two halves of a packed setting (<0x40) |
| 12 | 64 | channel-type setting (0–15 or 0x41) |

Out-of-range values are ignored by the firmware, as with SysEx. Changing
length / step size / direction restarts the pattern (stock firmware behaviour).

### BeatStep → host

- **CC 117 = version** in reply to a query.
- **State reports (v6)**, sent with the notifications below and scanned first
  each pass:

  | CC | value |
  |---|---|
  | 65 | playhead: current step 0–15 (time slot in the pattern; in reverse/random modes this is not the step number that sounds). Only while playing. |
  | 66 | loaded memory 1–16 (as last recalled/stored via panel, ch16 PC or SysEx `05`/`06`; 1 after power-up) |
  | 67 | transport: 127 playing, 0 stopped |
  | 68 | sync mode: 127 external, 0 internal |
  | 70 | (v9) rotation from home, 0..length−1 |
  | 72 | (v9) window start step, 0–15 |
  | 73 | (v10) change mode, 0–2 |
  | 74 | (v10) change timing, 0–5 |
  | 76 | (v10) change pending: 127 while a step size / length change waits, 0 when applied |
  | 69 | (v8) the step that sounds, 0–15, after direction is applied. Sent straight after every CC 65 while playing, even when the same step sounds again. Not sent until the first step has sounded. |

  How direction relates the two (firmware `0x0800B5F8`): forward = playhead;
  reverse = length − 1 − playhead; alternating = forward on even passes and
  reverse on odd ones; random = the firmware's random generator modulo the
  length. In alternating and random, CC 69 is the only reliable way to know.

  The playhead changes every step, so expect one CC per step while playing.
  Host-originated jumps *are* reported (as the new step), unlike other values.
- **Change notifications** (after CC 118 ≥64): the device sends the **full state
  once** (44 CCs: params 0, 2–12, 16 notes, 16 on/off), then **only changes**,
  whatever caused them (pads, knobs, shift functions, memory recall, MCC, host).
  Same CC numbers as the table above; step on/off reported as 0/127.
  - Values the host sets via ch16 are **not echoed**, unless the firmware
    rejected or clamped them, in which case the real value is sent.
  - The full state is 48 CCs (v6; 44 before).
  - Rate-limited: ≤8 CCs per firmware main-loop pass, and only while its
    256-byte USB TX ring is below 192 bytes. A memory recall's 32+ changes
    arrive over a few ms.
  - The "notifications on" flag is lost when the BeatStep resets, so
    **re-handshake on every USB connect**.
- **Bulk dump** (after CC 119): three SysEx messages in *set* format, so they
  can be sent back verbatim to restore:
  ```
  F0 00 20 6B 7F 42 02 00 50 (pp vv)×12 F7   params 0,2..12   (34 bytes)
  F0 00 20 6B 7F 42 02 00 52 (ss nn)×16 F7   step notes       (42 bytes)
  F0 00 20 6B 7F 42 02 00 53 (ss vv)×16 F7   step on 7F/off 00 (42 bytes)
  ```
  The `02 00 pp` set message accepts many `cc vv` pairs per message (stock too).

### Rotate and window (v9)

On the BeatStep, hold SHIFT+CHAN:
- **knob 4** rotates the pattern: clockwise right, anti-clockwise left, one step
  per detent, no end stops;
- **knob 5** moves the window start, wrapping both ways.

How it behaves:
- **Rotate** moves the stored steps (note and on/off) round inside the window,
  wrapping. The playback position doesn't move: the next step simply plays the
  shifted data. The changed steps are reported (CC 20–51) like any other edit,
  and the BeatStep's LEDs, editing and memory store all see the rotated pattern.
- **Home** is rotation 0. It resets on memory recall, length change and window
  move. A memory stored while rotated has the rotated pattern as its home.
- **Window:** playback runs from the start step for the pattern length,
  wrapping past 16. Start 14 with length 4 plays steps 14, 15, 16, 1. Steps
  outside the window keep their data. It's applied at playback, so changing it
  never restarts the pattern or loses sync. It isn't stored in memories.
- **CC 69** (sounding step) includes the window offset. **CC 65** (playhead)
  doesn't; it's still the time position, 0..length−1.

### Step size and length changes (v10)

Applies in EXT SYNC while running. In internal sync, or when stopped, changes
apply at once as stock.

**Change mode** (CC 73, SHIFT+CHAN+knob 6):
- 0 **restart**: step 1 starts on the clock the change applies (v5).
- 1 **phase lock** (default): the step is worked out from the clock count since
  phrase zero: step = (clocks ÷ clocks per step) mod length. The pattern is where
  it would be had it always run at the new setting.
- 2 **keep step**: the step after the current one starts on the change, at the
  new rate.

**Change timing** (CC 74, SHIFT+CHAN+knob 7): 0 end of the current step
(default), 1 beat (24 clocks), 2 bar (96), 3 end of pattern, 4 = 4 bars (384),
5 = 8 bars (768). Beats and bars count from phrase zero. Phase lock then also
waits for a step boundary of the new rate (on the same grid), so 1/16 → 1/4 can
wait up to a beat.

**Phrase zero** is the first clock after MIDI Start, or the clock after a **bar
sync** (CC 75). The BeatStep only plays after a Start, so the Start is normally
all it needs. To move the downbeat, send CC 75 just before it, like the playhead
jump. In phase lock it also lines the pattern up: step = 0 on that clock.

Details:
- When a change applies, the sounding note gets its note-off and the new step
  triggers on that clock, as with the playhead jump.
- **CC 76** reports a queued change (127) and its end (0), so the host can show
  "queued". There's no need to hold changes back on the host any more.
- While a shorter length is queued, the old timing plays the new length's steps
  (so reverse never goes below step 1).
- Mode and timing aren't stored; they're back to phase lock / end of step after
  power-on. Set them after the handshake if you want something else.
- Panel knobs 6 and 7 stop at the ends and show nothing on the BeatStep; the
  host sees changes as CC 73/74.

Nexus6 (from v10):
- Length and step size changes go straight to the BeatStep, which times them.
  (With `ENABLE_BEATSTEP_STOCK_FIRMWARE`, the "Quantise" toggle still holds back
  direction changes, and all three with older firmware.)
- "Changes" menu bar: **Mode** and **Change on**, saved with the scene and sent
  after every handshake.
- No automatic bar sync: the BeatStep only plays after a MIDI Start, and the
  clock after that Start is its phrase zero already. `beatstep barsync` sends one
  by hand.
- The pattern display's title shows "change queued" while one waits.
- Console: `beatstep mode <0-2>`, `beatstep changeon <0-5>`, `beatstep barsync`.

Nexus6 and stock firmware:
- **Default build:** with stock firmware (nothing answers CC 117), Nexus6 only
  sends the BeatStep clock and takes its notes. Settings, memory recall, step
  edits and the "Quantise" hold all need the patched firmware. The menu's
  "Firmware link" line shows "Stock fw: clock only".
- **`ENABLE_BEATSTEP_STOCK_FIRMWARE`** (commented out in `Config.h`) brings back
  the old way:
  - settings, memory recall and step edits sent as SysEx;
  - the "Quantise" toggle, which holds length, step size and direction changes
    until the phrase ends;
  - the playhead-based playing step for v6/v7.
- **Direction:** without that build option, direction changes apply straight
  away. They never restart the pattern.

Nexus6 modulation:
- **Parameters:** Rotation, Window start, Length, Step size, Direction, Swing
  and Gate can all be modulated. Length and step size need v10 to stay in phase;
  rotation and window start need v9.
- **Base value:** each Parameter's value is the base, and modulation is added on
  top. The menu controls, console and saved scenes set the base. A change the
  BeatStep reports (its panel, a memory recall, a rotation reset) becomes the
  new base, and isn't sent back.
- **Where:** on the BeatStep page, under "Modulation". Pick a Parameter, then
  set its value, range and modulation slots with the shared controls. There's
  no separate parameters page.

### Things not covered (yet)

- Pad/knob mappings (SysEx groups 1–6) are **not** reported or dumped. Playhead,
  memory, transport and sync are reported (v6) but not part of the dump.
- Don't map BeatStep pads/knobs to ch16 with CC 20–68 or 117–119; the host
  couldn't tell them from state reports.

## Gotchas still true with patched firmware

- **Memory numbering:** the firmware treats memory **0** as a special global
  block and **1–16** as the 16 memories. SysEx `05 nn` / `06 nn` take nn raw, so
  the existing 0-based `send_preset_change()` / `send_preset_save()` (with
  `/*1+*/` commented out) hit slot 0 for "pattern 1" and never use memory 16.
  PC on ch16 is already +1 (PC 0 = memory 1).
- **Store (`06`) writes flash**, masking USB interrupts and the BeatStep's
  SysTick for tens of ms. Avoid during playback. Set (`02`), recall (`05`) and
  all ch16 messages don't touch flash.
- **USB TX ring on the BeatStep is 256 bytes;** overflow silently drops its output
  (including its own notes). Polling with single-value SysEx gets (16-byte
  replies) should keep ≤ ~8 outstanding; better to use notifications or the dump.
- **RX FIFO on the BeatStep is 128 bytes.** The patched receive path keeps 16
  bytes reserved for clock and drops a whole SysEx rather than truncating it, so
  very large SysEx bursts can still lose SysEx (not clock). Pace bursts.
- **Pattern restarts (v5):** changing step size or pattern length restarts the
  pattern (firmware design). In EXT SYNC while running (host has sent Start),
  v5 performs that restart **on the next MIDI clock**, exactly like the first
  clock after a MIDI Start, so step 1 plays on that clock. Applies whatever sent
  the change (ch16 CC, SysEx, panel). Stock firmware (and v1–v4) restarted one
  main-loop pass *after* that clock, cutting off the first note of the new
  phrase. So send queued length/step-size changes just **before** the clock that
  should become step 1: in `on_phrase()`, which runs before that tick's clock is
  sent. (Until v10 support they went out in `on_end_phrase_pre_clock()`, a tick
  earlier, so they landed a clock early.) No MIDI
  Start/Stop is sent out of the BeatStep for these restarts. Direction changes
  don't restart. In internal sync, or when stopped, stock behaviour applies.
- **EXT SYNC at power-up (v4):** the BeatStep won't play from its own tempo
  until the host sends clock (or the user presses Ext Sync to go internal).
- **No power-on animation (v11):** the panel works straight away. (USB and MIDI
  always worked during the animation.)

## Host side

*This is a copy of `docs/BEATSTEP_PATCHED_FIRMWARE.md` from the
`original-beatstep-firmware-fixes` repo (v6, with the v7–v9 additions). Its two sections about the host
patch are left out here, because the host code has moved on: see
[beatstep-plan.md](beatstep-plan.md) for what the host does now.*

## Firmware internals (only if needed)

App image at `0x08002000`, STM32F103 (64 KB flash, 20 KB RAM). Patch code at
`0x0800CA60`–`0x0800D35E` (v6); patch RAM `0x20004000`–`0x2000443B` (above the
firmware's stack top `0x20001DB8`). Hooks: `0x0800A640` (USB unpacker →
`unpack2`), `0x0800B816` (main loop parser call → `loop_hook`, which handles the
ch16 queue / dump / notifications and then tail-calls the original parser
`0x0800BF84`), `0x0800B7E4` (end of startup → `boot_hook`, EXT SYNC), `0x0800B7F2` (main loop's
stock restart task → `restart_task_hook`), `0x0800C484` (parser's realtime
dispatch → `rt_hook`, clock-aligned restart and playhead jump), `0x0800C282`
(SysEx `05` recall → `sysex_recall_hook`). Sequencer state used by v6:
`0x200001C8` current step, `0x200001A8` ticks/step, `0x200001AC` gate-off
position, `0x200001CC` step-task position, `0x20000148` current memory (0-based),
`0x2000019C` running, `0x200001B0` sync mode. Source, linker script, `.led`
repacker and host-side tests are in this repo (`src/`, `test/`, `build.sh`).
