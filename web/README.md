# Penfield in the browser

The firmware compiled with Emscripten, in a web page: the screen, the menus and the sequencers,
with a built-in synth. The plan for the rest is `docs/web-version.md` (on the docs/web-plan branch).

## What works, and what doesn't yet

- **Works:** the screen, the encoder and buttons (on the page, or keys and the mouse wheel), the
  sequencers, the clock, and the MIDI matrix.
- **Sound:** the page plays what Penfield sends to the PC, the matrix's **PC : Host** outputs.
  The browser starts with the Euclidian drums and its channel 1 bass routed there. Route more in
  the matrix to hear them, or pick a Web MIDI device to send them to real gear.
- **Not yet:** USB and DIN MIDI devices, CV and gates, the serial console, and saving (a reload
  starts afresh).

## How it's built

- `pio run -e web` builds it, with Emscripten's `em++` on PATH. `env:web` is the desktop sim's
  settings, built by Emscripten (`web/toolchain.py`) with `web/src/web_main.cpp` as the main.
- The page itself is kipple-replicant's (`desktop/kipple-replicant/web/`). `web/page-config.js`
  says what it shows for Penfield.
- `.github/workflows/web.yml` builds it on GitHub and puts the page on the `gh-pages` branch.

To try a build by hand, put `penfield.js`, `penfield.wasm` (from `.pio/build/web/`), the page's
`index.html` and `kipple.js`, and `page-config.js` in one folder, and serve it:
`python -m http.server`, then open http://localhost:8000.
