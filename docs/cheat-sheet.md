# Penfield Session cheat-sheet

One page for playing. The details are in [session-clips.md](session-clips.md), [session-scenes.md](session-scenes.md), [session-knobs.md](session-knobs.md) and [session-mute.md](session-mute.md).

## The big picture

- **8 lanes** = the APC40's 8 columns. Each lane has one behaviour on it (EucDrums, FlexiArp, Turing, Progression, Neutron, Skulpt…).
- **Clips** (pads) remember a lane's sound and variation.
- **Scenes** (Scene Launch) are song sections plus that row of clips.
- **The project** holds everything else, and is where you fall back to.
- **Loading a project launches row 1.** So row 1 is "the start of the song".

## Lanes

| Do | Gets you |
|---|---|
| Track Select 1–8 | select that lane (the device knobs follow it) |
| Activator | mute / unmute, at once |
| Solo (tap) | solo just this lane |
| Hold Solo + other Solos | add / remove lanes from the solo |
| Shift + Activator / Solo | the same, at the next bar |
| Record Arm | **lock**: keeps this variation (solid light) |
| Hold Record Arm, or Shift + Record Arm | **freeze**: nothing changes at all (flashing light) |

Lock and freeze are saved with the project.

## Device knobs

| Do | Gets you |
|---|---|
| Device bank buttons 1–8 | page 1–8 of the selected lane |
| Press the lit bank again | flash the page's labels again |
| Session | open the menu page for these knobs |
| Shift + Session | go back to where you were |

Pages, by lane:
- **EucDrums:** 1 Groups (densities, master, mutation, shuffle), then two patterns per page.
- **FlexiArp:** 1 Groups, then 2–5 one channel each: pattern on top (steps, pulses, rotation, duration), its output below (degree, next mode, change every, octave).
- **Turing:** 1–4 one channel each: pattern on top, output below (low, high, limit mode, octave).
- **Progression:** 1 Harmony (walk, root, mode, rate; three octaves).
- **Neutron, Skulpt:** their own pages.

Patterns have numbers (Acid 1–4), outputs have letters (Acid Out A–D). Pattern 1 plays Out A unless you change its output. "Acid All", "Flexi All" and "TM All" in the MIDI matrix carry all four outputs at once.

## Acid slides on a CV output

1. Route the Acid output to one voice, e.g. "CV Output 1 A". "Auto" puts each overlapping note on a different voice, so nothing slides.
2. On that voice's settings, set **Slew** to **Leg**. (**On** slides between all notes.)
3. Set **Slew Rate** below 1.00, which means no slide. Lower is slower: try 0.50.

Slew settings are saved with the project. (Projects saved before today's build (27 December 2026) don't have them: set them, then save once.)

Leave Legato off on the Acid output to slide only on the pattern's slide steps. With it on, every note slides.

## Clips (pads)

| Do | Gets you |
|---|---|
| Empty pad | **store** the lane as it is now (no change in sound) |
| Stored pad | launch it at the next bar |
| Hold a stored pad | launch it at the next phrase |
| Tap a blinking pad | cancel that launch |
| Shift + pad | store now, replacing what's there (**keeps your tweaks**) |
| Clip Stop | at the next bar, go **home** (how the lane was before you launched) |
| Shift + Clip Stop | **let go**: keep the sound, stop following clips |
| **Hold Clip Stop + pad** | **delete** that clip |

Pad lights, in the lane's colour:
- off = empty;
- dim = stored;
- blinking = launching soon;
- bright = playing;
- **pulsing = playing, but tweaked since.** Shift + pad keeps the tweaks.

## Scenes (Scene Launch)

| Do | Gets you |
|---|---|
| Scene Launch | at the end of the phrase: that section, and that row's clips |
| Hold Scene Launch | the same, at the end of the 2-phrase cycle |
| Tap it again while blinking | cancel |
| Hold Stop All Clips + Scene Launch | section only, clips carry on |
| Bank Select ▲ / ▼ | scroll the 5 buttons through the 10 sections |

### Scene modulation (new, not all tried on the hardware yet)

| Do | Gets you |
|---|---|
| Shift + Scene Launch | **store**: the scene keeps how modulation differs from the project now |
| Hold Clip Stop + Scene Launch | **clear**: the scene forgets its modulation. The sound doesn't change |
| A scene starts | modulation goes back to the project's, then the scene's goes on top |
| …with **Record** lit | what's playing is kept; only the scene's goes on top |

- **Record** only matters when a new scene starts. It doesn't record notes or change clips. Off = modulation resets; lit = your modulation tweaks are kept.
- **The playing scene's button pulses** when modulation differs from what's stored. Shift + Scene Launch keeps it.
- **Unstored modulation is lost when the next scene starts**, unless Record is lit.
- **Relaunching the playing scene undoes modulation tweaks**, as relaunching a clip does. With Record lit, they stay.
- **Saving asks what to do with unstored tweaks:** see Projects, below.
- Clips don't hold modulation; scenes and the project do.
- **Parameter ranges count as modulation**: they're stored, saved and put back with it.

## Projects (menu: Project)

- **Save everything:** saves the project, its clips, its modulation (the project's and each scene's) and the system settings. If you have tweaks that aren't stored anywhere, to lanes playing a clip or to modulation, it asks once. None of the choices changes what you hear:
  - **Keep in clips/scene:** stores them in the playing pads and the playing scene;
  - **Keep in project:** they go underneath. You hear them when no clip or scene changes the same thing. The pads and the scene's button can still pulse, as they don't have the tweaks;
  - **Save without them:** they're lost when you load the project;
  - **Cancel.**
- **Save as new song:** the same, to a new project number, and switches to it.
- **Load**, then **Now** or **At next phrase**. At next phrase, the switch lands on the next phrase while you keep playing. With the clock stopped, it loads at once.
- **Import:** another project's settings (and clips) into this one, without switching.

**Loading doesn't clear the previous project's settings yet**, so some can leak into the next one. For a clean load: `clear project` in the console, then load.

To make sure everything is kept: **Save everything**, and choose "Keep in clips/scene" if it asks about tweaks.

## Console, if something looks wrong

- `clips`: the clip grid and memory;
- `clips unstored`: which lanes have tweaks not stored in a pad or the project;
- `scene`: sections, playing and queued;
- `scene info` / `scene info 3`: how much modulation each scene changes, or what scene 3 changes;
- `scene store 3` / `scene clear 3`: the same as the buttons; `scene clear all` clears every scene's modulation;
- `restore project`: bring back the version your last save replaced. The same command again undoes it;
- `diff project`: what your last save changed in the project's settings and modulation;
- `backup project`: copy this project, as last saved, to a new number named "… bak". Load that number to get it back;
- `clear project`: back to startup settings, with no clips. Files aren't touched, but **don't save straight after** unless you want this project empty;
- `load proj 3`: load a project;
- `lanes`: what's on each lane;
- `save all`: save everything. If there are tweaks, it asks you to add `store` (clips and scene), `project` or `without`. `save proj 3` and `save new` do the same.
