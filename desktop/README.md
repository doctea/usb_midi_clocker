# Desktop sim

The clocker, built as a Windows program. No Teensy needed.
It's for quick testing of menus, the sequencer, save/load and so on.

## Build and run

The stand-ins for the Teensy core are the [kipple-replicant](https://github.com/doctea/kipple-replicant)
library, a git submodule in `desktop/kipple-replicant`. After cloning or pulling, fetch it with:

```
git submodule update --init
```

You need MinGW gcc from MSYS2 (`pacman -S mingw-w64-ucrt-x86_64-gcc`).
The build finds it in `C:\msys64\ucrt64\bin` (or set `MINGW_BIN`), so it needn't be on PATH.
The exe has the MinGW runtime linked in, so it runs on its own:

```
pio run -e desktop
.pio/build/desktop/firmware_desktop.exe
```

Options:
- `--port N`: TCP port for the remote viewer (default 7777).
- `--sd DIR`: folder that stands in for the SD card (default `sd_card_files`).

The log goes to the console.
Only one sim can use a port at a time; a second one says so and exits.

If it crashes, it prints the fault and an `addr2line` command that names the file and line.

## See the screen

Connect the remote viewer to the TCP port instead of a COM port:

```
python ../my_libraries/mymenu/remote_viewer/viewer.py socket://localhost:7777
```

Knob, push, Back and Select work the same as with the real unit.
`--auto-sweep-pages` and `--headless` work too.

## Debug console

The firmware's text console (`help` lists the commands) is on the same port.
The viewer has no way to type into it, so connect a terminal instead:

```
python -m serial.tools.miniterm socket://localhost:7777
```

Useful commands include `save proj 0`, `load snapshot 0` and `tempo 133`.
Only one connection at a time: connecting the terminal disconnects the viewer.

## Smoke test

`desktop/tools/sim_smoke_test.py` boots the sim on port 7787 with a temporary SD folder. It checks:
- viewer frames;
- knob input;
- that the files saved after save, restart, load and save again match the first save.

```
python desktop/tools/sim_smoke_test.py
```

It needs the viewer's Python packages (`pip install -r ../my_libraries/mymenu/remote_viewer/requirements.txt`).

`desktop/tools/sim_midi_test.py` checks MIDI through a loopback port pair (by default Windows MIDI Services' "Default App Loopback (A)"/"(B)"):
- clock out;
- CC out;
- notes through the matrix;
- clock in;
- that the PC MIDI settings are saved.

It also needs `pip install mido python-rtmidi`.

## What's real and what isn't

Real:
- the app and library code, the menus and the sequencer;
- the clock (uClock in software-timer mode);
- save/load;
- PC MIDI (`usbMIDI`): one Windows MIDI In and Out port, picked on the "PC MIDI ports" page (see README-DESKTOP.md).

Not there yet:
- DIN MIDI. Serial1..8 go nowhere.
- SysEx.
- USB host devices. `ENABLE_USB` is off.
- CV in/out and gates. There is no I2C or SPI hardware, so these do nothing.
- Timing. Windows timer jitter is about 1 ms, which is fine for logic but no good for judging clock tightness.

## How it works

- `desktop/kipple-replicant/include/` comes first on the include path. It stands in for the Teensy core and hardware libraries: `Arduino.h`, `SD.h`, `Wire.h` and so on. Its `src/` has `Serial` over TCP, the SD-card-as-a-folder, `usbMIDI` on Windows MIDI ports, and the crash handler.
- `ILI9341_t3n.h` is a stand-in for the screen driver. It draws into memory, so mymenu's real display code runs unchanged.
- `stdint.h` makes `int32_t` and the other fixed-width types the same C++ types as on the Teensy's ARM compiler (for example `long` rather than `int`); the build turns that on with `KIPPLE_REPLICANT_TEENSY_INTS`. The code has overloads that rely on that.
- `desktop/src/` holds Penfield's own `main()` (it calls `uClock.run()` each loop, so the library's `main()` is off with `KIPPLE_REPLICANT_NO_MAIN`) and the MIDI port picker page (`desktop_midi_menu.cpp`, added after the firmware's `setup()`).
- The build defines `DESKTOP_SIM`, `CORE_TEENSY` and `ARDUINO_TEENSY41`, so the code takes its Teensy paths. ARM-only code also checks `__arm__`, which is off here.
