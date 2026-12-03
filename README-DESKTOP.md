# Desktop sim: quick start

Run the clocker as a Windows program and see its screen in the remote viewer.
More detail is in [desktop/README.md](desktop/README.md).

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

## Options

- `--port 7778`: use another port (then use `socket://localhost:7778` in the viewer).
- `--sd D:\some\folder`: keep the saves somewhere else.
