# Penfield in the browser

The firmware compiled with Emscripten, in a web page: the screen, the menus and the sequencers,
with a built-in synth. The plan for the rest is `docs/web-version.md` (on the docs/web-plan branch).

## What works, and what doesn't yet

- **Works:** the screen, the encoder and buttons (on the page, or keys and the mouse wheel), the
  sequencers, the clock, and the MIDI matrix.
- **Sound:** the page plays what Penfield sends to the PC, the matrix's **PC : Host** outputs.
  A fresh start routes a few parts there, each on its own channel (so its own voice and Mix
  knob): the Euclidian drums and channel 1, Acid A (with new patterns), and Turing A and D, kept
  in key. Route more in the matrix to hear them, or pick a Web MIDI device to send them to gear.
- **Knobs:** each is a modulation source (its group is "Knobs"). The Rhythm, Arps, Turing, Acid
  and Harmony knobs each drive one parameter, in the last of its three slots. The User knobs are
  free: pick them in any parameter's slots, or open a slot's L and turn one.
- **Buttons:** Play/Stop, Restart (at the next bar), Tap tempo, Panic, and Start afresh.
- **Saving:** the SD card is kept in the browser's storage, so saved projects are still there
  after a reload. Start afresh forgets them.
- **Not yet:** USB and DIN MIDI devices, CV and gates, and the serial console.

## How it's built

- `pio run -e web` builds it, with Emscripten's `em++` on PATH. `env:web` is the desktop sim's
  settings, built by Emscripten (`web/toolchain.py`) with `web/src/web_main.cpp` as the main.
- `web/src/web_penfield.cpp` has the knobs, the buttons and the fresh start. `web/idbfs.js` keeps
  the SD card in the browser's storage.
- The page itself is kipple-replicant's (`desktop/kipple-replicant/web/`). `web/page-config.js`
  says what it shows for Penfield.
- `.github/workflows/web.yml` builds it on GitHub and puts the page on the `gh-pages` branch.

To try a build by hand, put `penfield.js`, `penfield.wasm` (from `.pio/build/web/`), the page's
`index.html` and `kipple.js`, and `page-config.js` in one folder, and serve it:
`python -m http.server`, then open http://localhost:8000.
