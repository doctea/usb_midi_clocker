# Desktop sim: quick start

Run the clocker as a Windows program and see its screen in the remote viewer.
More detail is in [desktop/README.md](desktop/README.md).
For people trying the demo exe, with no build needed: [QUICKSTART-DESKTOP.md](QUICKSTART-DESKTOP.md).

Commands are for PowerShell, run from this folder (`usb_teensy_clocker`).

## One-time setup

1. Install MSYS2 from https://www.msys2.org, then in the "MSYS2 UCRT64" terminal:
   ```
   pacman -S --needed mingw-w64-ucrt-x86_64-gcc
   ```
2. Install the viewer's Python packages:
   ```
   pip install -r ..\my_libraries\mymenu\remote_viewer\requirements.txt
   ```

## Build

```
~\.platformio\penv\Scripts\pio.exe run -e desktop
```

Or pick the `desktop` env in VS Code's PlatformIO bar and press Build.
The build finds MinGW in `C:\msys64\ucrt64\bin` itself; set `MINGW_BIN` if it's somewhere else.

Close the sim first if it's running, or the build fails with "Access is denied".

## Run

```
.pio\build\desktop\firmware_desktop.exe
```

It has no window of its own: the log goes to the console, and the screen is in the viewer.
Saves go to the `sd_card_files` folder (made if missing).
Stop it with Ctrl+C.

## Connect the viewer

In a second terminal:

```
python ..\my_libraries\mymenu\remote_viewer\viewer.py socket://localhost:7777
```

The knob, push, Back and Select controls work as on the real unit.

## MIDI

The sim's "PC USB" MIDI (what the real unit sends to and gets from the computer) goes to Windows MIDI ports.
To connect it to a DAW or other app, use a loopback port: a virtual cable between two programs.

1. Make loopback ports. Either:
   - Windows 11 with Windows MIDI Services already has "Default App Loopback (A)" and "(B)": what goes out on A comes in on B, and the other way round.
     The sim uses A for In and Out; the other app uses B.
   - Or install [loopMIDI](https://www.tobias-erichsen.de/software/loopmidi.html) and make two ports, e.g. "clocker out" and "clocker in".
     The sim's Out goes to "clocker out" and the other app listens on it; the other app sends to "clocker in", which is the sim's In.
2. In the viewer, open the **PC MIDI ports** page and pick the In and Out ports. The choice is saved.
3. Don't let the sim's Out loop back into its own In, or it hears its own clock and Start.

What goes over it:
- **Notes and CCs:** route them in the MIDI matrix with the "PC USB In" sources and the "PC : Host" targets.
- **Clock out:** on the **PC MIDI** behaviour page (Clock out on/off, divider). It's on by default in the sim.
- **CC outputs:** the PC MIDI page has 8 CC parameters (CC number and channel are settable). Like other parameters, they can be modulated.
- **Clock in:** send Start and clock from the other app, and the sim switches to external clock.
- SysEx isn't supported.

## Publish a new demo build

The demo exe lives in the GitHub Release `desktop-sim`, not in the repo (it's 48 MB). The quick start links to it.
After building and testing, replace it with:

```
gh release upload desktop-sim .pio\build\desktop\firmware_desktop.exe --clobber -R doctea/usb_midi_clocker
```

From WSL, use forward slashes: `.pio/build/desktop/firmware_desktop.exe`.
The link stays the same. `gh` is the GitHub CLI; run `gh auth login` once first.

## Options

- `--port 7778`: use another port (then use `socket://localhost:7778` in the viewer).
- `--sd D:\some\folder`: keep the saves somewhere else.
- `--list-midi`: list the Windows MIDI ports and exit.
- `--midi-in NAME` / `--midi-out NAME`: use these MIDI ports this time, instead of the saved choice.
