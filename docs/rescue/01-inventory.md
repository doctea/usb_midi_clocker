# Change inventory (since 23 Aug 2026)

Safety net: every repo has a local tag `rescue/2026-11-30-before-cleanup` at the state before cleanup started. Nothing is lost whatever we decide below.

Scope: about 190 commits across 11 repos. Most of the tangle is in `usb_teensy_clocker`, where 60 commits often mix unrelated features. The libraries are mostly on `main` already, so the plan is to leave library history alone and make targeted fixes only.

**Out of scope:** Microlidian and Compulidian. They'll never need Session. The only constraint is not to break how they use the shared libraries, so Session-specific code stays in this repo, or behind opt-in APIs in the libraries.

**How to use this file:** put `KEEP`, `UNSURE` or `DROP` in the **Call** column, plus any notes. "My read" is based on commit messages, diff sizes and spot-reading, not a full code review, unless it says otherwise.

---

## A. Keepers you named

| # | Feature | Where | Notes |
|---|---|---|---|
| A1 | Context help, go-to jumps, quickjump history, flash messages, unified viewport scrolling | mymenu (main), parameters `ee034da`, seqlib `c324a4f` | `00666aa` is a single 2,900-line commit. Fine to keep; just know it's one big block. |
| A2 | Remote viewer (glitch-free) | mymenu `4f2ff91` | **Depends on foundling shared serial (B11)**, so that is effectively a keeper too. |
| A3 | ALI controller debounce and improvements | `input_ali_controller.h` | The last commit `25fdfa4` rewrote ~900 lines of this file *together with* Session. Need to confirm the version you like is that one. |
| A4 | APC40 core: banked knobs, transport, tempo knob | apc40mkii lib, `behaviour_apc40mkii.h` (non-Session parts) | The behaviour file mixes this with Session code, so it will need separating rather than cherry-picking. |
| A5 | MIDI Learn, more/movable mod slots, multiplier operator, output graphs | parameters `57564a2`, `6d8343e`, `fecc39e`… | `73652f8` is self-described as "slightly dubious" (graph update timing). Worth a glance later. |
| A6 | saveloadlib in-memory subtree snapshots and diffs, partial loads | saveloadlib `c20e355`, `b577971`, `ad88292` | Also contains Session-specific pieces (`replace_with_transition`, `apply_strict`, prepared values). Keep the library and decide on those pieces once the Session design is settled. |
| A7 | Arena and memory improvements (fast startup) | mymenu `95f193f`, functional-vlpp `4f4e3aa`, main `32d2d39`, `857694e`/`e996113` | |
| A8 | i2c debug features | main `ca7c1bc`, parameters `0c36d42` | The i2c helpers in *parameters* are an odd home. Fine for now. |
| A9 | MIDI routing (per-connection policies, matrix overhaul, behaviour connection panels) | main Aug–Oct, mymenu ActionList `02c681f`, `format_menu_line` | UX improvements are deferred. Includes `docs/midi-note-routing.md`. |

---

## B. Not mentioned yet: needs your call

| # | Feature | Where | What it is | My read | Call |
|---|---|---|---|---|---|
| B1 | **uClock shuffle and sync overhaul** | uClock `fix/external-sync` (37 commits ahead of its main), seqlib/midihelpers global shuffle | Shuffle made global rather than per-behaviour; tracing; timing fixes; "hugely improved timing" | Commit messages include "LLM contribution", "changes that I don't really understand", "working perfectly a moment ago then went all fucksy". Later ones sound settled. **High-risk area you don't fully own.** Does timing feel solid now? | KEEP: believe this to be solid in its current form. |
| B2 | **External CV clock sync, tap tempo, low-PPQN sync** | uClock `045c6c9`, `d9ef835`, `add6b01`; midihelpers; main `21ac5fb` | Sync to 1-PPQN CV clocks, phase aligning | Messages say "continue work trying to get…". Unclear whether it was finished. | KEEP: also believe to be solid.  unless i am mistaken then uClock is in a good state and was not affected by any of the Session mess. |
| B3 | **USB host reconnect and crash hardening** | USBHost_t36 `fix/crashes` (incl. a 1,462-line LLM change), main `93d4500`, `a62563e`, crash-report and USB diagnostic logs in `storage.cpp` | Survives Compulidian being reset or unplugged; reconnects devices | Later commits say "seems very stable now" and diagnostics were split out. Probably a keeper if it's been stable for you. Note it runs on a fork branch, not master. | KEEP: although i wonder if we have hit some regressions, this was solid and can also likely be disregarded during the Session cleanup. |
| B4 | **Queued USB MIDI TX / APCMini dropped notes** | USBHost_t36 `dbce112`, main `a75c6c3`, `f9098f9`, midihelpers `91def0a` (TinyUSB queue for Compulidian) | Stops packets being lost under load | Sounds like a straightforward win. | KEEP: believe all OK and unaffected by session mess. |
| B5 | **CV output: calibration, bipolar, Pooled/Direct/Off modes, Park** | parameters `db218c5` (884 lines), main `4502e85`, README section | | Large but self-contained, and documented in the README. | KEEP: all good. |
| B6 | **Arpeggiator / flexiarp fixes, stuck-note workarounds, panic** | main Oct 24–25 | | Small targeted fixes. `debug_notes.md` says the stuck-note cause is still unknown. | KEEP: all good here, out of scope of session mess. |
| B7 | **Harmony features** | midihelpers `4297a21` (true inversions, chord naming, roman numerals), `3a1baab` (harmony walking, modulatable harmony), `1284c0c` (random progressions); main chord display panel prototype | | Relevant to the Session design (a "harmony track"). The chord panel is self-described as a prototype. | KEEP: although prototype/not tested properly, this is functionality that i wanted and that i will iterate on in future. |
| B8 | **seqlib pattern features** | Mutate Every, quantisation hooks for Nexus6, Euclidean UI naming and combining, unique seed IDs, MIDIOutput init fix | | Mostly small, clear improvements. `c324a4f` is a roundup commit that also contains Session hooks. | KEEP -- except I'm not sure what the 'Session hooks' are, so we might need to review that. |
| B9 | **Project and scene storage** | main `be01b6f`, `aadad64`, `f1ec19c`, `storage.cpp` | Project menu load/save reorganisation, system-settings tidy, scene slots 8 → 16, **queued scene loads** (`queue_scene_load`), `scene_before_apply` | Overlaps with the Session design: these "scenes" are the third meaning of the word. Need to know what you use day to day. | I think this is where we hit one of our confusions; I believe that these started life as 'Sequences' many years ago, then were renamed to 'Scenes' a year or two back, and now have been renamed yet again to 'Snapshots' or similar?  A Project owns 16 of them; we need to figure out how all this will fit into the new design and hierarchy.  |
| B10 | **Debug tooling beyond i2c** | `debug_console.h` (+744 lines of serial commands), MIDI note diagnostics and note debug console, uClock debug menu, USB debug menu, `dintest`, gate debugging tools, RTC, improved debug page, linker script and RAM1 stack guard | | Lots of it, partly gated behind build flags. Some valuable, some one-off investigation aids. The serial `session …` commands go with Session. Suggest deciding per tool. | KEEP: all good, except for the Session stuff, which we will want to review and replace where necessary for our new design. Finding that having console commands to debug, troubleshoot and inspect is very useful. |
| B11 | **foundling shared serial debug** | foundling, adopted in every library (`Serial_printf` → `Debug_printf`) | Prevents debug output corrupting remote-viewer frames | Required by A2, so effectively KEEP. | KEEP. |
| B12 | **USB typing-keyboard input changes** | `input_keyboard.h` (in `25fdfa4`) | Probably "all inputs behave like the panel" work | Tangled into the Session commit. Needs a look. | KEEP i think - likely was part of bringing all the inputs into line. Not terribly important during this work, anyway. |
| B13 | **Small fixes** | Turing double-ownership (`19223d4` + parameters `is_saveable_host_owned_elsewhere`), MCP23S17 gate atomicity `fa78703`, removal of `Serial_flush()` from `do_tick()`, palette size fix | | Look like clear wins. | KEEP. |
| B14 | **platformio.ini reorganisation** | `62a3be9`, `2db9f7e` | Env/flag layout | Needed for whatever we keep. Will review alongside. | KEEP. |
| B15 | **Host test harnesses** | `test/` (7,000 lines across 17 files) | node/python scripts that regex-extract code from headers and compile it with stand-ins | Brittle. They break whenever code moves and prove little about hardware. Per your earlier guidance, keep only what's cheap and useful. **Suggest dropping the extraction-style ones and keeping `test/native/` real-code tests.** | Although tests to ensure that changes and improvements do not introduce regressions and for agents to test algorithms can test bug hypotheses is very good, I fear that some of what we have is not useful and just wastes time and tokens; maybe native tests in C/C++ would be more worthwhile than the javascript tests that we seem to have acrued. Your advice here is valuable. |
| B16 | **Docs written by agents** | `debug_notes.md`, `test/README`, README "Session" section, `SESSION_CAPTURE_HANDOFF.md` | | Session docs get replaced by our own design doc. `debug_notes.md` holds real open observations worth keeping. | Some of these docs definitely garbage filled by agents that may or may not be accurate or representative of my actual desires. Often very dense and hard for me to read and understand. The SESSION_CAPTURE_HANDOFF in particular was my effort to get a grip of the situation after LLMs had made a mess of things, and yet I feel it still does not really help. |
| B17 | **APC40 extras** | Clip pads/track buttons as parameter inputs (compile-gated), 8×8 device knobs, scene-launch buttons → arranger sections, native blink (`1aa6f75`, "fuknose if it will work") | | Scene-launch → arranger will be decided by the Session design. Blink is an untested library primitive. | track faders, device knobs are good; the rest i think we have to plan and assess as part of our upcoming work.  I am suspcious that the Blink stuff does not work or does not take advantage of teh actual native features of the APC40mk2; understanding the available documentation for the device will be crucial here. |
| B18 | **apc40mkii repo hygiene** | Vendored `external/rtmidi`, untracked CMake output (`CMakeFiles/`, `.sln`, `cmake_install.cmake`) | | Needs a `.gitignore` entry. Ensure firmware builds exclude desktop sources. | This was a good start at an independent library to abstract the apc40mkii controls and allowed me to do so to test on my native host instead of the target device, which helped a lot, and explains why there are those extra files and folders. Still think it is a good idea to keep this as a separate library and for it to have responsibility for hardware interaction, while our app (or maybe even a new library?!) should deal with the whole "Session" concept.|

---

## C. Session mode: the mess (to be redesigned, not triaged line by line)

| Piece | Where | Fate |
|---|---|---|
| `SessionController` (baseline, diff, transition, undo, quantize enum, lane modes) | `include/session_controller.h` (673 lines), `src/session_controller.cpp` (294) | Replace, guided by the new design. Ideas may survive. |
| Session menu page | `src/mymenu/menu_session.cpp` (400) | Page shape (grid, focus, target picker, go-to) probably survives. |
| Session code inside the APC40 behaviour | `behaviour_apc40mkii.h` lines ~278–690 plus `#ifdef ENABLE_SESSION` blocks | Move out into a thin adapter. |
| Session target registration | `behaviour_euclidianrhythms.h`, `behaviour_turingmachine.h`, `session_controller.cpp` | Concept survives (needs "what is a track?" answered). |
| Strict/prepared apply hooks | seqlib `Patterns.h` (`SL_PreparedValue`), saveloadlib | Keep only if the new design needs transactional apply. |
| Serial `session …` commands, README section, handoff doc, `test/session_host_test.js`, `--session` APC tests | | Replace. |

Known behaviour of the current prototype, verified in code:
- Mute and Solo only block launches. They don't silence anything.
- Quantize is stored and displayed but never used. Launches are immediate.
- APC Scene Launch buttons drive *arranger sections*, not Session rows.
- The "only one setting captured" bug is unresolved.
