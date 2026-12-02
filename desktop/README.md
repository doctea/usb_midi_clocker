# Desktop sim

The clocker, built as a Windows program. No Teensy needed.
It's for quick testing of menus, the sequencer, save/load and so on.

## Build and run

You need MinGW gcc from MSYS2 (`pacman -S mingw-w64-ucrt-x86_64-gcc`).
It must be on PATH while building and running:

```
PATH=/c/msys64/ucrt64/bin:$PATH pio run -e desktop
PATH=/c/msys64/ucrt64/bin:$PATH .pio/build/desktop/firmware_desktop.exe
```

Options:
- `--port N`: TCP port for the remote viewer (default 7777).
- `--sd DIR`: folder that stands in for the SD card (default `sd_card_files`).

The log goes to the console.

## See the screen

Connect the remote viewer to the TCP port instead of a COM port:

```
python ../my_libraries/mymenu/remote_viewer/viewer.py socket://localhost:7777
```

Knob, push, Back and Select work the same as with the real unit.

## What's real and what isn't

Real: the app and library code, the menus, the clock (uClock in software-timer mode), the sequencer and save/load.

Not there yet:
- MIDI. Nothing is connected (Stage 2 adds PC MIDI ports).
- USB host devices. `ENABLE_USB` is off.
- CV in/out and gates. There is no I2C or SPI hardware, so these do nothing.
- Timing. Windows timer jitter is about 1 ms, which is fine for logic but no good for judging clock tightness.

## How it works

- `desktop/shim/` comes first on the include path. It stands in for the Teensy core and hardware libraries: `Arduino.h`, `SD.h`, `Wire.h` and so on.
- `ILI9341_t3n.h` is a stand-in for the screen driver. It draws into memory, so mymenu's real display code runs unchanged.
- `stdint.h` makes `int32_t` and the other fixed-width types the same C++ types as on the Teensy's ARM compiler (for example `long` rather than `int`). The code has overloads that rely on that.
- `desktop/src/` holds `main()`, `Serial` over TCP, and the SD-card-as-a-folder.
- The build defines `DESKTOP_SIM`, `CORE_TEENSY` and `ARDUINO_TEENSY41`, so the code takes its Teensy paths. ARM-only code also checks `__arm__`, which is off here.
