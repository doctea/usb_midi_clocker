# Notes for agents working on Penfield (previously Nexus6; repo usb_midi_clocker)

Teensy 4.1 firmware: a clock, MIDI/USB hub and generative sequencer for Eurorack. See [README.md](README.md).

## Read first

- **Current work:** [docs/rescue/](docs/rescue/). The plan being built is [05-session-v1.md](docs/rescue/05-session-v1.md). Ideas *not* being built yet are in [04-session-vision.md](docs/rescue/04-session-vision.md). Don't build things from the vision doc unless asked.
- **C/C++ style:** `C:\Users\doctea\AppData\Roaming\Code\User\prompts\cpp-formatting.instructions.md`. Read it before writing C++. In short:
  - tabs;
  - long calls and signatures get one argument per line, with `)` on its own line;
  - avoid ternaries except trivial ones;
  - indent `#ifdef` with the surrounding code;
  - long conditions get one clause per line, starting with `||` or `&&`;
  - use guard clauses;
  - `snake_case` variables, `CamelCase` types, no trailing underscores;
  - `if`/`else` bodies go on their own lines.
- **APC40 mkII protocol:** `../my_libraries/apc40mkii/APC40Mk2_Communications_Protocol_v1.2.pdf`. Check LED and knob behaviour against it, and against the verified-behaviour notes in that library once they exist. Don't guess.

## Working rules

- **Builds and uploads are done by the user.** Agents can run host-side checks and tests only.
- **Shared libraries** live in `../my_libraries/` and are also used by other projects (Microlidian, Compulidian). Don't break their existing APIs. Keep Penfield-specific code in this repo, or behind opt-in features in the libraries.
- **Small, understandable steps.** Each one is tried on the hardware by the user before the next. Don't pile up unverified features.
- **Separation:** controller code (APC40, APCMini…) only translates input into named actions and draws feedback. The rules live elsewhere. Menu, controllers and the serial console call the same functions. Heavy work runs in the main loop, never in USB or clock callbacks.
- **Tests** are mainly for agents to check their assumptions. Prefer a few small C++ tests that run the real code. Don't write regex-extraction test harnesses. A passing host test is not proof that something works on the hardware, so don't report it as such.
- **Docs for the user:** plain language, short sections, no walls of dense text. Design questions get a **You:** line for the user to answer.
- **Serial console** (`include/debug_console.h`): the user values console commands for inspecting and debugging.
  - A command that belongs to one behaviour goes in that behaviour's own class and files, as methods called from `debug_console.h`. See `print_console_help()` and `execute_console_command()` in `behaviours/behaviour_beatstep.h`. Don't make separate console files for these.
  - A command that isn't tied to one behaviour goes in its own header, like `midi/midi_note_debug_console.h`.
- **Do not commit to repos yourself, unless explicitly asked to for a task or session**.  You may ask to do so, and tell me what changes you intend to commit and why, if we reach solid milestones, but do not actually perform the commit unless explicitly instructed.

### Keep checks proportionate.

For small or visual changes (layout, labels, text sizes), reason from the code you've already read and hand it over for a hardware try. Don't build scratch harnesses, stub classes or throwaway compiles to prove simple arithmetic.
If a fact would take more than a quick look to establish (screen size, how a library behaves), ask me in one line instead of digging. I can usually answer from the hardware straight away.
Host tests are for real logic (state machines, rules, maths with edge cases), not for re-checking what a diff plainly does.
Before a deep dive, say in one sentence what you're unsure about and why it matters.

