# Clocker desktop demo: quick start

The clocker is a MIDI sequencer and clock that normally runs on a small hardware box.
This is a Windows version of it.
Here's how to get it sending drum patterns and MIDI CC to your DAW or other music software.

## 1. Get the files

- **The program:** download [firmware_desktop.exe](https://github.com/doctea/usb_midi_clocker/releases/download/desktop-sim/firmware_desktop.exe) from the [Desktop sim release](https://github.com/doctea/usb_midi_clocker/releases/tag/desktop-sim) and put it in a folder of its own. Its saves go in a `sd_card_files` folder next to it.
- **The screen viewer:** the program has no window of its own; you see its screen and use its controls through a small Python app.
  1. Install Python from [python.org](https://www.python.org/downloads/) (tick "Add python.exe to PATH" in the installer).
  2. Download [the viewer](https://github.com/doctea/mymenu/archive/refs/heads/feat/desktop-sim.zip), unzip it, and find the `remote_viewer` folder inside.
  3. Open a terminal in that folder (in Explorer: right-click the folder → "Open in Terminal").
  4. Make a Python "virtual environment" there. It's a private set of packages for the viewer, so nothing else on your PC is affected. Then install the viewer's packages into it:
     ```
     python -m venv venv
     venv\Scripts\python -m pip install -r requirements.txt
     ```
     This only needs doing once. It makes a `venv` folder inside `remote_viewer`.
     (Using `venv\Scripts\python` directly means you don't need to "activate" the venv, which PowerShell often blocks.)

## 2. Make a loopback MIDI port

A loopback port is a virtual MIDI cable between two programs on your PC. Use either:
- **Windows 11 with Windows MIDI Services:** it already has "Default App Loopback (A)" and "(B)". Whatever is sent to A comes out of B, so the clocker uses **A** and your DAW listens on **B**.
- **loopMIDI** (free): install it from [tobias-erichsen.de](https://www.tobias-erichsen.de/software/loopmidi.html), then click **+** to make a port, e.g. "clocker". The clocker sends to it and your DAW listens on it. Keep loopMIDI running.

## 3. Start it

1. Double-click `firmware_desktop.exe`. A console window opens with its log; leave it open. Windows may warn that it's from an unknown publisher: click "More info", then "Run anyway".
2. In a terminal in the `remote_viewer` folder, run:
   ```
   venv\Scripts\python viewer.py socket://localhost:7777
   ```
   A window shows the clocker's screen. It's already playing.

### Controls

The hardware has a knob you can push, plus two buttons: **Back** and **Select**.
In the viewer, use the keyboard; click the viewer window first so it gets the keys.

| Key | Does |
|---|---|
| Left / Right (or D / F) | turn the knob |
| Enter (or B) | push the knob |
| Backspace (or A) | Back. Hold it to open **QuickJump**, a list of pages to jump to. |
| N | Select: the extra button. What it does depends on where you are (see below). |
| [ / ] | previous / next page |
| Z | double-size window, on/off |
| S | save a screenshot (a .png in the `remote_viewer` folder) |
| C | copy the screen to the clipboard |
| Q | quit the viewer (the clocker keeps running) |

How to move around:
- Turning moves between pages. Push to go into a page, then turn to move between items.
- Push to change an item, turn to pick a value, and push again to set it.
- Back gets you out again.

**The bottom line of the screen** shows what each control does right now:

| Symbol | Control |
|---|---|
| ring | turn |
| filled dot | push |
| ◀ (left triangle) | Back |
| ◀ with a line under it | hold Back |
| ▶ (right triangle) | Select (N) |

**Select (N)** is a shortcut whose job changes with the item. For example:
- on a page you haven't gone into, it opens the page;
- in the MIDI matrix, it opens an options panel for the highlighted source or target;
- on a modulation source, it jumps to that source's page.

When it does something useful, the ▶ hint on the bottom line says what.

## 4. Pick the MIDI port

1. From the **Main** page, turn **one step left**. That reaches the last page, **PC MIDI ports**.
2. Push to go in, then go to **MIDI Out**. Push, turn to your loopback port (**Default App Loopback (A)**, or your loopMIDI port), and push.

The choice is remembered. Leave **MIDI In** as None for now.

## 5. Send the Euclidian drums to your DAW

1. Go to the **MIDI** page and go into it. Turn one step to **MIDI Matrix** and push.
2. Turn until **EucRhythms ch10** is highlighted in the left-hand list, and push.
3. Turn until **PC : Host : 1** is highlighted in the right-hand list, and push. It's now connected.
4. Press Back to leave the matrix.

Tip: instead of pushing in step 3, press **Select (N)** with the target highlighted. That opens an options panel for the connection (e.g. "EucRhythms ch10 -> PC : Host : 1").
- Push on **Connected** to connect or disconnect it.
- **Paused**, **Channel** and **Quantise** change how notes go through.
- The **Jump to** rows go to the source's or target's own page.

In your DAW, make a drum instrument track that takes MIDI from the loopback port (port **B** if you used Windows' loopback) on **channel 10**.
The notes are General MIDI drums: 36 kick, 38 snare, 42 closed hat, and so on.
The patterns are on the **Euclidian Rhythms** and **EuclidianDrums** pages.

## 6. Send MIDI CC

The **PC MIDI** page has 8 CC outputs, "CC 1" to "CC 8". They send CC 20 to 27 on channel 1 by default.

To make CC 1 move with the cymbal hits:
1. Go to the **PC MIDI** page and go into it. Turn to **Parameters for PC MIDI** and push.
2. Under **CC 1** you'll see **Output CC** and **Output MIDI Channel** (change them here if you like), then four modulation rows: **Cymbal 2**, **Splash**, **Vibra** and **Ride Bell**.
3. Turn to the **Cymbal 2** row and push. Turn twice to reach the **%** amount, push, turn right until it's around 100%, and push.

CC 20 now jumps up on each cymbal hit and falls away.
In your DAW, MIDI-learn a knob to it, or route CC 20 on channel 1 to something.

To use a different source, push on the source's name (e.g. **Cymbal 2**) and turn. You can pick envelopes, LFOs, random sources and more, and each shows a preview.

## 7. Clock

The **PC MIDI** page also sends MIDI clock, Start and Stop. **Clock out** is on.
To make your DAW follow the clocker's tempo, set it to sync to external MIDI clock from the loopback port.
The tempo is shown on the **Main** page (e.g. `@ 120.00`).

## 8. Save

- **Project** page → **Save**: keeps the routing (step 5) and the CC numbers and channels. It's loaded again when you restart.
- **Sequencer** page → Snapshot **Save**: keeps the patterns and the modulation amounts (step 6). After a restart, use **Load** on that page to get them back.

## If something's wrong

- **No MIDI arrives:** check the console window. It should say `MIDI out: <your port>` when you pick the port. Check that the DAW is listening on the other end of the loopback.
- **The viewer can't connect:** make sure `firmware_desktop.exe` is running first. Only one viewer can connect at a time.
- **It hears its own clock:** don't set **MIDI In** to the same loopMIDI port as **MIDI Out**. (Windows' A/B pair is fine for both.)
