# Session mode: design notes

> **Split on 2026-12-02** into [04-session-vision.md](04-session-vision.md) (every idea) and [05-session-v1.md](05-session-v1.md) (what we build first). This file stays as your working notes and holds the **DeviceBehaviours** reference at the bottom.

**How to use this:** each decision has a **You:** line. Write anything there: half-formed thoughts, "unsure", or questions back. You don't need to pick a letter. I'll fold your answers in and keep this file tidy.

---

## 1. The goal

Make Nexus6 jammable from the APC40:
- hear something good, keep it, and come back to it later;
- give a jam structure: switch between sections for peaks and troughs;
- try things out and **revert nicely** to where you were.
- pre-plan some things, like chord progressions or key changes, tempo changes, etc., so you have a roadmap for the jam, and can avoid getting stuck on looping over the same loops for too long.
- record automation and play it back - trigger transitions, risers, and other dynamic changes during the jam.
- map controls to parameters and play with them during the jam.

## 2. Your original brief (summary of [00-original-brief.md](00-original-brief.md))

- **Scale back song mode.** Too many sections and too clunky. The only part you use is changing chord progressions from the APCMini.
- **Scenes (rows)** set the musical context: chord progression, scale, key, time signature, tempo, maybe half-time/double-time. They launch at the next phrase from Scene Launch.
- **Clips (pads)** are "hot launch presets". They change *some* things (groups of modulation/MIDI mappings, pattern settings, maybe note or automation loops, transitions) in time with bars or phrases.
- **Clips and scenes remember how to undo themselves.**
- Know what the "defaults" are, and save only what changed. See what a scene, clip or snapshot *will* change before launching it.
- Pre-load from SD and apply when needed. PSRAM is always available.
- **Quick win:** lock and unlock a good Euclidean or Turing pattern from the APC40, and see on the APC40 that it's locked.
- Don't tie it too closely to the APC40.

## 3. Added since (from our conversation)

- What works now: 8 faders and other controls that can be mapped to parameters.  Good example that I use currently is mapping 4 faders to EucDrums 4 Density Group amounts, shuffle amounts, and other modulation parameters.
- Quick **mute/solo**: cut and restore elements:- drums, bass, chord synths, leads; modulations.
- Quick **routing** changes: e.g. EucDrums → DrumTriggers, FlexiArp 1 → CV 1+2.
- **Pad modes**: clips; a routing matrix; maybe more.
- **Device knobs** map to and control inner settings of the selected lane?
- **Lane selection:** determine which lane is currently active for the device knobs to control.  Device banks to be mapped accordingly; the selection can be changed via dedicated buttons or a combination of controls; visual feedback should indicate the active lane; should be able to choose to map knobs to places where they can be accessed without changing lanes.
- **Device banks:** groupings of device knobs that can be mapped to different lanes or parameters. Switching banks allows access to more controls without changing the physical layout.
- **Context awareness:** device knobs and banks can adapt to the current musical context, such as the active scene or clip, to provide relevant control options without requiring manual remapping.
- Perhaps device knobs can map to the menuitems that directly relate to the underlying 'base'/default values, not just indirectly via parameter modulation.  Provide a way to access and modify these base values quickly without having to navigate through multiple menus.  Possibly indicate via the LED rings the current value or status of these base parameters - maybe even animate them according to modulation (perhap show modulation depth by default, maybe some button combo to switch to show base values, or a visual indication when a parameter is being modulated, or switch to showing base values when knob touched and then timeout back to modulation view).
- **Visual feedback:** ensure that the current lane, device bank, and any active mappings are clearly indicated on the hardware or software interface, so the user always knows what is being controlled.
- **Mapping flexibility:** allow users to assign device knobs and banks to different lanes or parameters as needed, providing a customizable control layout.  Be able to save those mapping layouts -- perhaps as system-level presets, or project-level presets.
- (maybe) **Preset management:** provide a way to save and recall different configurations of lanes, device banks, and mappings, so users can quickly switch between setups for different musical contexts.

## 4. What a "good bit" is

- **Euclidean:** its pre-modulation settings (pulses, rotation, steps, duration… plus seed). Recalling these is enough. *(Later idea: also snapshot the modulation values at that moment.)*
- **Turing:** its actual notes (`events`) and mutation locks. That's the only way, because it mutates over time.
- **FlexiArp:** its current pattern and output settings; any modulation applied to it; since it is based on Euclidean, most of the same things will apply here, but FlexiArp also has more going on in its Outputs.
- **Other devices:** similar principles apply; capture both the base settings and any active modulation to ensure a complete snapshot of the device's state.
- Current chord progression; and key/scale information, as these define the harmonic context for the devices and patterns; make possible to restore the musical context accurately when recalling a clip or scene, but also to mix together -- for example, use the chord progression from one good bit but with a different key/scale.

Settings and modulation are already saveable, so should not need much additional work to store them.

## 5. A possible shape (to react to, not decided)

- **Lanes = columns = behaviours.** Each column represents a lane, which is associated with a specific behaviour. Only one clip can be active per lane at a time, and launching a new clip in the same lane will revert the previous one before applying the new settings.
- **Scenes = rows = musical context.** Each row represents a 'scene'/song section.  That can include a chord progression, and optionally key, scale, time signature, tempo. Scene Launch queues it for the next phrase.
- **Clips = pads = partial presets.** A clip holds a chosen set of values: one behaviour's settings, a set of routing pauses, and so on. It launches according to the quantisation settings for that clip (e.g., next phrase, next bar, next beat; the APC40 has a row of buttons labelled for setting such things already).
- **Undo by remembering:** when a clip launches, it first remembers the *current* values of exactly what it's about to change. **Clip Stop puts those back.** No baseline needed.
- **Track strip buttons:**
  - **Record Arm** = lock/unlock that column's behaviour's mutating settings, with its LED showing the lock *(the quick win)*;
  - **Activator**: presuming that this is the button marked 'A/B', used in Ableton to assign the lane to the left or right of the crossfader. This button has three states available: off, yellow, and orange.  Since our system doesn't deal in audio, we don't have a direct equivalent for the crossfader assignment. Perhaps it could be repurposed for another function (what...?).
  - **Solo**; affects only the lane's assigned behaviour, pausing routing connections for other lanes as needed. since it can only show one colour value, perhaps use a combination of LED states or blinking to indicate solo vs muted status.
  - **Track Select** = the currently selected lane, affects what the device knobs control.
- **Mute/solo** pauses routing connections for the lane's assigned behaviour. The matrix can already do that.

---

## 6. Decisions

### D1. What does a Scene set?
Chord progression almostly certainly. Also key, scale, time signature, tempo, half-time? All optional per scene ("leave as is" by default)?

**You:**

### D2. Are clips tied to their row?
- **a.** Ableton-style: the whole grid is always available. Launching a scene also launches the clips in its row, but you can launch any clip any time.
- **b.** Clips belong to their scene: the pads show the current scene's clips, so changing scene changes the pad layout.

**Lean:** **a**. It's simpler to picture, and the grid stays the same.

**You:**

Somewhat torn on this, but I think **a** probably is easier to understand for now.  I think we should also be able to launch clips independently of the scene, without being restricted to the current row.

It also makes sense to be able to have different modes for the pads, such as clip launching, routing matrix, and chord editing, depending on the current context or user selection.

### D3. What is a column?
- **a.** A fixed "thing": drum groups 1–4, Bass, Arps… Each column's clips change that thing, and its strip buttons lock or mute it.
- **b.** Just 8 slots. A clip can change anything, and columns only decide "one active clip at a time".

**Lean:** **a** for the first version: easy to understand, and lock/mute have an obvious target. Clips that change routing or modulation could live in a column of their own later.

**You:**

I am leaning towards each column (lane) having an assigned DeviceBehaviour.  When a clip is launched in that column, it modifies the settings of that specific behaviour. This makes it clear which lane affects which part of the system and allows for straightforward lock and mute functionality.  When a lane is selected, the Device Knobs section should reflect the current settings of that lane's behaviour, allowing for direct manipulation and feedback.  The Device Lock toggle should probably keep the Device Knobs section on the selected lane at the point it was enabled, so that the user can make adjustments without affecting other lanes until the lock is released.

### D4. Keeping a good bit
Press an **empty pad** and it stores the column's current settings there. Shift + full pad overwrites. Delete via the menu or a Shift combo.

**You:**

### D5. Launch, switch and revert
- Press a pad → apply its values at the next bar, remembering what was there before.
- Press another pad in the same column → switch.
- **Clip Stop** → revert to what was there before the first launch.
- Tweaks made while a clip is active are lost on revert. That *is* the "go back to where we were"; but we should also allow the user to commit those tweaks to the current pad, or to save them to a new pad, so that the modified settings can be stored and recalled later.
  - (thinking; maybe we could allow each pad to have two sets of values: one for the original clip and one for the committed tweaks; and we could use the A|B crossfader assign control and LEDs to indicate which set is currently active?)

### D6. Lock on the APC (quick win)
Record Arm per column toggles the pattern's existing **Lock**, and its LED shows it.

**You:**

This implies that each Behaviour has a concept of what it can Lock, and the Lock functionality should be implemented in a way that respects the specific capabilities and constraints of each Behaviour.  For some behaviours it is obvious what can be locked; for others, perhaps there will be nothing that can be locked -- or perhaps it opens up an avenue for us to have mutating settings for other Behaviours, too (e.g, we could have chord progressions mutate over time or in response to other events or modulation, and then lock them in place when we want to preserve one).

One further idea worthy of exploration but not committed to is that the lane's 'Track Fader' could determine the amount or chance of mutation for the parameters controlled by that lane; for example, at 0 it could mean no mutation/locked, in the middle there would be gradual mutation, and at 127 it would ensure mutation; something akin to how the Turing Machine (the original hardware Music Thing Modular device) locking works. This would allow for dynamic modulation that is influenced by the performer's real-time adjustments, adding an expressive layer to the behaviour's evolution.

### D8. Pad modes
Clips first. Then a Routing matrix (pad = connection on/paused). Maybe a chord editor like the APCMini's. Which buttons switch modes gets decided after reading the APC40 protocol doc, playing with the device, and seeing what feels natural.

### D10. Song mode and the 16 project "Snapshots"
If scenes take over from song sections, does the arranger playlist go away? What about the 16 SD-card slots (once Sequences, then Scenes, now "Snapshot" in the menu)?

**Lean:** leave both alone at first and retire them once Session covers what you use.

**You:**

I think that Scenes probably are the same thing as song sections.  The arranger playlist might still be useful for linear arrangement, but the primary interaction in Session would be through Scenes and Clips.

The existing 16 SD-card slots are also probably closely related to Scenes.  The precise relationship between all these things is currently undecided and murky, and we do need to make some decisions to clarify it.

I think the hierarchy may be something like this:-
- System
  - Project
    - Scenes
      - Clips

Scenes might have additional properties or settings beyond just containing Clips, such as key, tempo, or modulation information, which could influence how Clips behave within them.  Clips from other scenes might need to adapt, override, or be constrained based on the Scene they are launched into.

We might also consider the idea that a Project (Set?) contains multiple *Songs*, and that each *Song* contains multiple Scenes. This would allow us to organize Scenes into larger musical structures, and potentially provide a way to navigate and manage Scenes more effectively within a Project.  A Set would be the top-level container for all musical material within a Project; it might encompass multiple Songs and provide a running order for them.  Transitions between Songs and Scenes could be handled in a variety of interesting ways, such as crossfading parameters, tempo changes, or key modulation.

This might help clarify the relationship between Scenes, Clips, and the higher-level musical structure, and guide how we implement features like pre-loading, saving, and transitioning between different parts of a project.

We could eventually end up with a bunch of saved Scenes, Clips, and Songs that can be sequenced, recalled, reused, recombined and reorganized to create new musical arrangements and compositions, providing a flexible and powerful framework for live performance and studio work.  One idea for example is that at the start of jam, an hour-long performance could be constructed from pre-existing Songs, Scenes and Clips, allowing for spontaneous creativity while maintaining a coherent musical structure; this approach could also facilitate collaborative performances, where multiple musicians contribute and manipulate different elements in real-time.  Broad parameters could be randomly generated at the start of a jam that lay out a rough map of the performance and changes within it; cycling and modulating through keys and scales over the space of an hour, and other elements adjusted dynamically as the performance unfolds.

### D12. Saving
Session is RAM-only first, then saved with the project. Pre-loading from SD and "show me what this will change" come later.

**You:**

---

## 7. Suggested build order

Each step is small, and built and tried by you before the next.

1. Remove or simplify the old Session code where useful (it stays safe in the `rescue/…` tag).
2. Keep, improve, iterate UX and ability to assign DeviceBehaviours to Lanes.
3. Persisting assignments of DeviceBehaviours to Lanes, and other relevant settings, so that the configuration remains consistent across sessions - makes things easier for us to test and develop and iterate if we can recall what we've already done when testing new features or making changes.
4. Start designing a way for DeviceBehaviours to expose things to be used via the APC40; a 'mutation lock' control, and its parameters and controls to the Session, allowing for dynamic interaction and modulation during performance.  Currently thinking that the Device knobs section could be used to manipulate these parameters in real-time, providing immediate feedback and control to the performer.  Since the Device Knobs also has illuminated buttons that could be used to switch 8 banks of parameters, this would allow for quick access and visual feedback for multiple sets of controls; for example, the EucRythyms device could have its 4 global density parameters and other Sequencer settings on one bank, and other banks could allow direct control over the parameters for the individual patterns within that device.
5. **Locking on the APC40** (Record Arm plus LED; visual feedback for locked tracks).
6. **Clips:** indicate status using blinking modes, colour changes; use Behaviour's colours as the visual reference; ability to keep a good bit, launch at the bar, switch, revert.
7. **Scenes:** chord progression per row, launched on the phrase.

Later: routing pad mode, more scene settings (key, tempo…), automation clips, "show what will change", fills, morphing.

## 8. Reference

**APC40 mkII surface:**
- **Clip grid:** 8 tracks × 5 rows of RGB pads. Bank arrows scroll it one column/row at a time so that it is easy to keep track of where we are.
- **Scene Launch:** 5 buttons on the right, one per row. **Stop All Clips** sits below them.
- **Per track:** Clip Stop, Track Select/Quantize selector row, Activator (numbered button: track on/off), Crossfader assign (A/B/off), Solo, Record Arm, a fader, and a knob (Pan/Sends/User banks).
- **Device section:** 8 knobs, available in 8 banks, plus bank/device buttons. These follow the *selected* track in Ableton.
- **Transport:** Play, Record, Session, Shift, Tap Tempo, Nudge, Tempo knob.

**Prior art: Microlidian snapshots (Apr 2026).** 8 menu slots that saved and loaded only the Turing patterns' played notes and mutation locks.

**Principles:**
- APC40 code only translates button presses. Session model lives elsewhere.
- Menu, APC and serial console all call the same functions.
- Heavy work happens in the main loop, never in USB or clock callbacks.
- Code should be modular, with clear separation between input handling, session logic, and output rendering, where it does not increase complexity unnecessarily. It should follow my documented code formatting guidelines, and aim to be easy to read and maintain. Short, readable comments should be used to explain the reasoning behind non-obvious decisions, describe the intent of code blocks, functions and expected behaviours, and to clarify complex sections of code.
A session should be able to represent the current state of all clips, scenes, and tracks independently of the APC40, allowing for consistent behaviour across different input and output devices.
A session should also manage the relationships between clips, scenes, and tracks, ensuring that actions such as launching a scene or stopping a track are correctly reflected in the session state and subsequently in the APC40's visual feedback.



# DeviceBehaviours

A non-exhaustive list of DeviceBehaviours and 'devices' in our system that are candidates to be mapped to Lanes, along with a brief description of their expected behaviours, their parameters and settings, and interactions with the session model and how they might present themselves.  I will try to focus on what already exists and functions here, rather than describing hypothetical or future behaviour unless otherwise stated - but the code is the authority on what actually exists.

There may well be some devices or behaviours that are not yet documented here, or that exist only in the code without a clear mapping to the session model.

You can look at the code for these to get a better understanding of their implementation details, features, parameters, responsibilities, and how they could interact with the session model.

There is a lot here -- it may take some time to fully understand all the behaviours, their interactions, and how we may want (or not) to expose them via the session model and controls.  Feedback welcome.

Some features shared by multiple behaviours include:-
  - a 'NoteLimit' feature that can effectively lock the range of notes they respond to or generate. This allows for control over octave ranges, since not all devices can utilise the full MIDI octave range. The NoteLimits can also be modulated, to dynamically adjust the active note range based on musical context or modulation sources, for example over the course of a bar or phrase.  NoteLimit defines a minimum and maximum note value, and a policy for what happens if a note falls outside each of those bounds: Drop (do not play) or Wrap (wrap the note into an octave that is in the range).
  - chord and scale-aware quantisation.
  - 'Machinegun' and 'Drone' modes:
    - 'Machinegun' mode trigger rapid, repeated notes or events, often used for rhythmic effects - for example, if I route the Prog.Bass to the Neutron, by default that plays a held note for the entire bar. With 'Machinegun' mode enabled, it instead triggers repeated notes at a defined rate, while the note is held.
    - 'Drone' mode sustains notes or events for extended periods; the first note in each bar is sustained for the duration of the bar.

- **EucDrums**:
  - Based around EuclidianSequencer, EuclidianPattern and MIDIOutput.
  - Patterns: has many of these - 20 in total. They are generative, Euclidian-based sequences that determine when drum triggers occur. Each pattern has its own set of modulatable parameters that influence the generation and behaviour.
    - Typically I use 8 of those patterns/Outputs, routed to CV Gate trigger outputs.
    - 5 of these instead trigger envelope generators for modulation purposes.
  - Outputs: Represent the individual drum triggers that a Pattern activates, translating them into MIDI drum messages routed to the appropriate drum outputs - typically one of the Gate channels.
  - Density Channels: 4 of these in the EucDrums behaviour/sequencer; each Pattern belongs to one of these channels.  The density channel value influences the density (pulses) of drum triggers generated by the Pattern.
  - Each Pattern can be independently modulated, allowing for dynamic changes in rhythm and density over time.
  - Each pattern can also be assigned to a Shuffle Group, which applies the timing and groove of that Group's Shuffle Pattern.  This allows for coordinated rhythmic variations across groups of patterns (e.g., shuffle hihats but not kicks).  The shuffle amount for each group can be modulated, allowing for dynamic changes in the shuffle intensity over time or by external control.
  
- **FlexiArp**:
  - Also based around a EuclididanSequencer, with the same capabilties as the drum EuclidianPatterns, but only 4 patterns in total.
  - Instead of triggering simple drum outputs, the FlexiArpOutputs that are driven by the patterns generate MIDI note messages, typically routed to a synthesizer or other melodic instrument.
  - Those FlexiArpOutputs have their owns sets of parameters that control aspects such as note duration, chord/scale degree, rules for how the degree may move within the scale, NoteLimits.

- **TuringMachine**:
  - A generative sequencer inspired by the Turing Machine concept.
  - Typically used for melodic or rhythmic pattern generation.
  - Uses the system's musical clock.
  - Has its own set of parameters that control sequence length, probability of note changes, and other generative aspects.
  - Outputs MIDI note messages that can be routed to synthesizers or other MIDI-capable devices.

- **Skulpt**:
  - An external MIDI synthesiser that receives MIDI note messages we send it.
  - It receives MIDI note messages from sources routed to it (such as FlexiArpOutputs or Prog.Chords).
  - It has its own set of parameters that control aspects such as oscillator modes, cutoff, polyphony, envelope settings, and effects; we map those as parameters on our side, allowing us to control the synthesiser remotely through modulation and our session model.

- **CraftSynth**: 
  - Another external MIDI synthesiser similar to Skulpt.

- **Bedge**:
  - Behringer Edge drum machine.
  - Main thing is that it receives MIDI clock.  It has its own idiosyncratic sequencer and sound engine, meaning it generates its own drum patterns and sounds internally rather than relying on external MIDI note messages.

- **Neutron**:
  - Behringer Neutron semi-modular synthesiser.
  - Receives MIDI note messages from sources routed to it, such as FlexiArpOutputs or Prog.Chords.  Typically, I use this for basslines, driven by the Prog.Bass MIDI source, but also sometimes route the BeatStep sequencer to it.
  - Limited parameters controllable via MIDI; mainly note on/off, velocity, and pitch, but it also has an assignable modulation output that can be controlled via MIDI CC messages.

- **CV Outputs**:
  - Each CV Output Behaviour has 4 individual CV outputs, each of which can be independently configured and modulated, or used as MIDI note destinations.  Appropriate gate triggers are also sent via the corresponding gate outputs in response to MIDI note messages.
  - Control voltage outputs that can be used to modulate external analog synthesizers or other CV-controllable devices.
  - Typically driven by modulation sources within the session model, such as LFOs, envelopes, or routed MIDI.
  - Each CV output has its own set of parameters and settings, including slew rate, NoteLimits, and voltage range.
  - They also honour Pitch Bend, and have modulation slots that can be applied in addition to the primary CV signal, allowing for complex modulation routing and dynamic control over the output voltage.
  - The CV outputs can be used in both monophonic and polyphonic contexts, depending on how the modulation sources and MIDI routing are configured within the session model.  There is a setting to 'Pool' each CV output (which means it is used by MIDI routed to the overall MIDI endpoint for the Behaviour), or they can be set to only respond to their own specific MIDI channel, or they can be set to not respond to MIDI at all (for example if they are being used purely as CV modulation outputs).

- **Progression/Conductor/Arranger**:
  - Manages the overall musical progression, including chord changes, key modulations, and section transitions.
  - Outputs MIDI messages that convey the current chord and key that are used to set the global pitch quantisation for all MIDI and CV destinations.
  - Has routable outputs for the current chord, the bass note of the current chord, and the top note of the current chord.

- **Gate Sequencer**:
  - A behaviour that generates gate signals based on a sequence of steps, controlled via the APCMini.
  - Controls 8 tracks (rows) of 8 beats (1 beat = 1 Quarter Note aka 24 ticks - so 4 steps per beat) each.
  - Each step can be set to OFF, ON, or several variations of multiple triggers per beat.
  - Can be used instead of or in addition to other MIDI drum sources, such as EucDrums.