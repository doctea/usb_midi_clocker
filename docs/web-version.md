# Penfield in a browser: plan

How to get from the desktop sim to a browser version that does most of what the real unit does.
Questions for you have a **You:** line.

---

## Where things stand (2026-12-25)

- **The desktop sim** runs the real firmware as a Windows program: menus, sequencer, save/load, and PC MIDI on a Windows MIDI port. It has no USB host devices, DIN MIDI, CV or gates. See [desktop/README.md](../desktop/README.md).
- **The Kipple examples** run in a browser now, at https://doctea.github.io/Kipple-examples/. They use a copy of the sim's Arduino stand-in, built with Emscripten.
  - Screen, encoder and buttons, a pot slider, a built-in synth, and Web MIDI out.
  - Notes are scheduled 30 ms ahead, so the browser's frame gaps don't make timing uneven.
  - The pages publish from GitHub Actions on every push.
- **The libraries** now build with clang, which Emscripten uses. A few desktop-compiler fixes went into their develop branches on 25 Dec.
- **The sim's `stdint.h` trick** (making `int32_t` a `long`, as on the Teensy) should carry over: `long` is 32 bits in WebAssembly too.

## What a browser version is good for

- **A demo anyone can try**, with no hardware: open a link, hear it, click through the menus.
- **A way to use your controllers without the Teensy:** an APC40 or Beatstep plugged into the laptop shows up in the browser as a MIDI port.
- **Development:** a faster loop than flashing the Teensy, with screenshots and scripted input.

**You:** Which matters most? It decides the order below. The demo needs looks and the built-in synth. Using controllers needs device support and steady timing.

---

## Steps

Each step is small, and you try it in the browser before the next one.

### 1. The desktop env, built for the browser

Make the existing `desktop` env build with Emscripten, with the same features as the Windows sim.

- A `web/` folder next to `desktop/`, holding a build script, `web_main.cpp` and a page, like kipple-examples.
- The page shows the screen and has knob, Select and Back buttons, plus the keys from the remote viewer.
- No MIDI yet. The Windows MIDI code (`desktop_midi_winmm.cpp`) stays out of this build.

Likely snags:
- MinGW-only bits in `desktop/src`: the crash handler and Windows sockets for the serial port.
- `delay()` busy-waits. Fine at start-up, but it mustn't be called while playing.

**You:** Is a `web/` folder in this repo right, or would you rather keep it in its own repo?

### 2. PC MIDI through Web MIDI, and the console

- `usbMIDI` goes to a Web MIDI output and comes from a Web MIDI input, picked on the page. This replaces the "PC MIDI ports" page.
- Clock in from a DAW works the same way.
- The debug console gets a text box on the page in place of the serial port, so `help`, `tempo 133` and so on work.

### 3. Saving that lasts

- The SD card folder lives in browser storage (Emscripten's IndexedDB file system), saved after every save.
- Buttons to download the whole card as a zip, and to load one. Projects can then move between the browser and the real SD card.

### 4. Steady timing

The browser only gives the page time between screen refreshes, and pauses background tabs.

- Run the firmware in a Web Worker, which keeps running between frames.
- The worker sends each screen frame and each MIDI message, with its due time, to the page.
- The page sends MIDI with Web MIDI's own timestamps, which only work on the page, not in a worker.
- uClock keeps its software timer. The aim is no audible jitter at 120 BPM with the tab in the background.

### 5. USB devices through Web MIDI ports

Penfield recognises USB devices by vendor and product ID. The browser only gives port names.

- A table matching port names to devices, for example "APC40 mkII" to the APC40 behaviour (`vid 0x09e8, pid 0x0029`).
- The USB host stand-in pretends that device is plugged in. The behaviour's own code then runs unchanged.
- Start with the APC40 mkII, then the Beatstep.
- SysEx is needed for some devices, such as the Beatstep's patched firmware. Web MIDI asks the user's permission for SysEx separately.

**You:** Which devices first, after the APC40?

### 6. DIN MIDI devices

- Each `Serial1..8` MIDI port can be given a Web MIDI port on the page, for example a USB-MIDI interface's outputs.
- The serial behaviours (Neutron, Bitbox and so on) then work as they do on the unit.

### 7. CV and gates

- **Show them first:** gate LEDs and CV values next to the screen.
- **Later, maybe:** send CV and gates out through a DC-coupled audio interface, like Expert Sleepers or VCV Rack do. That's a bigger job, and has to be tried with real hardware.

---

## Things to decide along the way

- **One shared stand-in.** Penfield's `desktop/shim` and kipple-examples' copy have started to drift apart. Kipple's has input hooks and Linux support; Penfield's has the `stdint.h` trick, sockets and Windows MIDI. Once step 1 works, they could become one small library that both use.

  **You:** Worth doing, and if so, what name? Perhaps `kipple-sim`.
- **Public demo or private tool.** If the browser Penfield is public, it needs a built-in synth and a first page that makes sense without the hardware. If it's just for you, it can stay plainer.

## Not now

- An on-screen APC40 (a clickable picture of the controller).
- Audio from the Penfield sounds themselves, beyond a simple synth for demos.
- Mobile layouts for the full Penfield menus.
