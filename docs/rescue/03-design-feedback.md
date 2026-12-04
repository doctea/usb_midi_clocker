# Feedback on 02-session-design.md

My feedback after reading your expanded design notes and checking the code behind them. Each point has a **You:** line, so reply there or in chat.

---

## 1. Overall

The goals hang together, and the "DeviceBehaviours" section is really useful. I now understand the system much better.

The main risk is **scope**. The doc now covers Session (clips, scenes, lock, mute), a lane-aware control-surface system, mapping presets, Songs and Sets, and generated hour-long jams. All of them are good ideas. But trying everything at once is how the last attempt got tangled.

**Suggestion:** split the doc in two.
- **Vision:** keep every idea. No commitment.
- **Version 1:** a short list we actually build, in small steps.

I can do the split if you like.

**You:**

Perfect.  Sounds good.  Make it so.

---

## 2. The jigsaw: three kinds of control

This is the most important thing I found. There are three different jobs for the APC40's controls, and they fit together best if we keep them separate.

### A. Performance mappings: what works today
Faders, the 24 track knobs and the 64 device-knob slots (8 banks × 8) are each a **modulation source**. MIDI Learn puts one into a parameter's modulation slot. Your fader → Density Group mappings work this way.
- These don't care which lane is selected.
- They're saved inside the parameter's modulation slots.

### B. Lane remote control: what you want the device knobs to do
The device knobs follow the **selected lane** and edit **base values** directly, like Ableton's device controls. Each behaviour offers "pages" of up to 8 controls, and Bank ◀▶ flips pages.
- The APC40's knobs are endless encoders with LED rings that we set. Switching lane or page just redraws the rings, so nothing jumps.

### C. Lane state: clips, lock, mute
Pads store and recall states. Record Arm locks. The track strip mutes and solos.

**The clash:** today *all 8* device-section buttons select one of 8 global banks, which is job A. Device knobs can't be "64 global learnable sources" *and* "follow the selected lane" at the same time.

**Suggestion:**
- **Faders and track knobs (32 controls) stay job A:** global, MIDI-learnable, as now.
- **Device knobs become job B:** they follow the selected lane.
- The 8 device buttons get the jobs printed on them:
  - **Device ◀▶** = previous/next lane (or a part within the lane);
  - **Bank ◀▶** = previous/next page;
  - **Device Lock** = pin the knobs to this lane (your idea);
  - leaving **On/Off**, **Clip/Dev View** and **Detail View** free (e.g. for switching pad modes).

Question: do you have MIDI-learned mappings on the **device knobs** that you rely on today?

**You:**

Some thoughts about "Each behaviour offers "pages" of up to 8 controls, and Bank ◀▶ flips pages.":
  - Wondering if the 8 illuminated bank buttons should indicate which page is currently active, providing visual feedback for the user, and change the page selected also when pressed.
  - This would make it easier to see at a glance which page of controls is currently active, reducing confusion when switching lanes or pages.
  - The visual feedback could also help prevent accidental changes to the wrong page, as the user can immediately see which page is active before turning any knobs.
  - The 'Device < >', 'Bank < >', 'dev on/off', 'dev lock', 'clip/dev view', 'detail view' text is written on the device such that i interpreted it to be the *shifted* mode; maybe that was not a correct interpretation.  but i think it probably does make sense, too?  i don't know what the intended default would be, if not that; open to your insight and feedback.
  - If the text indeed represents the shifted mode, it might be helpful to have a clear visual indicator for when the device is in shifted mode versus default mode, to avoid confusion for the user; maybe we could flash all 3 of the transport LEDs while shift is held, or something like that.
  - There is also a 'Bank' button to the right of the 'Shift' button, and it can be illuminated too. Perhaps that is actually the 'shift' button for the functions I just mentioned? again, open to your insight and feedback on how we could best use these controls to allow for flexibility and intuitive control and visual feedback.
  - Also open for use seems to be the 'Dev on/off' and 'Dev lock' buttons; presumably it would not make sense to just have 'Dev on/off' do the same thing as the Activator.  Perhaps it could be an on/off control for the bank itself, allowing the user to quickly enable or disable the entire bank of controls without affecting device settings.
  - the 'Clip/Dev View' button could make sense to cycle between the different pad modes (clips, matrix, etc) for the selected device?
  - The 'Detail View' button could be used to toggle between a detailed view of the selected device and a more general view, providing quick access to in-depth control when needed. (shown on the screen, presumably).  I'm thinking of the case of the Euclidian-based behaviours, where each Pattern may be one of this device-knob-banks, and switching to the page on screen quickly might be useful.
  - Overall, the goal seems to be providing clear visual feedback for the user about the current state of the device, the active page, and any shifted modes, while also allowing for flexible control and access to the device's functions.

### Showing modulation on the LED rings
Because each knob carries on from whatever value its ring shows, showing the *modulated* value would make the next turn start from there and jump the base value. I don't believe the APC40 knobs are touch-sensitive, so "switch view when touched" probably isn't possible. Worth checking on the hardware.

**Suggestion:** rings show the base value. "Is modulated" could be shown another way later, e.g. a different ring style.

**You:**

Indeed, they aren't touch sensitive.  'When touched' would mean 'when turned', in that case.  Being able to show the modulated value on the LED rings would therefore require a different approach - such as showing the base value while turning and for a short timeout period afterwards and then reverting to the modulated value?  But I think showing modulated values can come in a later iteration, once the basic visual feedback and control scheme is solidified.

---

## 3. Lane = DeviceBehaviour: good choice, with four consequences

Each behaviour is already one branch of the settings tree. "Capture this lane" is just "capture this branch", and saveloadlib already does that quickly.

### 3a. Clips would also capture your fader mappings
Every parameter saves its base value **and all its modulation slots**, as a single setting. So a clip of a lane includes whatever you'd MIDI-learned at capture time. Launching an older clip (or reverting) could quietly undo a mapping you made later.

This conflicts with section 4 of your doc ("capture any active modulation").

**Suggestion for v1:** clips skip modulation slots and keep base values and settings only. That matches what you said about Euclidean patterns. Modulation sets could come later as their own thing.

**You:**

If not already implemented this way, then I think we could scope mappings separately from scene/project scope, so that clips/snapshots? do not override or interfere with the global or project-level mappings; or perhaps have a dedicated "mapping lane" that is independent of clips and scenes; or be able to have clips that are explicitly enabled to include or exclude mappings. Worth thinking about; but for v1, it might be simplest to keep mappings entirely separate from clips.

### 3b. What "Lock" means differs per behaviour
- EucDrums: 20 per-pattern locks, plus a sequencer **seed lock**.
- Turing: per-pattern lock, plus per-step mutation locks.
- Others: nothing yet.

**Suggestion:** a tiny optional "lane lock" hook each behaviour can implement. Default is "nothing to lock", so its Record Arm stays dark. For EucDrums, lock could mean all patterns plus the seed.

**You:**

Sounds good.  The idea of a tiny optional "lane lock" hook per behaviour seems flexible and should cover the different locking needs without complicating the UI for behaviours that don't require it.  Overall, this approach seems like a good balance between flexibility and simplicity.

We may also want to be able to have multiple locks for a lane -- I'm thinking about how EuclidianDrums has so many individual patterns within it, and that is difficult to fit completely into this model.  Perhaps we could allow a behaviour to define multiple lock points, each with its own UI indication, so that users can selectively lock different aspects of a lane; I'm thinking that maybe locking by /Density Group/ might be a reasonable approach for EucDrums, where each density group could have its own lock, as well as a global lock for the entire lane.  How we map that to controls/UI is a question that will need some thought and discussion!

### 3c. Mute means different things for sources and destinations
- **Generators** (EucDrums, Turing, FlexiArp, Progression): mute = pause their **outgoing** connections.
- **Destinations** (Neutron, Skulpt, CV outputs): mute = pause their **incoming** connections.

The routing matrix can do both today. "Mute modulations" is a different mechanism, so leave it for later.

**You:**

Indeed. The distinction between how mute works for generators versus destinations is important to keep in mind when designing the lane and clip interactions. It ensures that muting behaves intuitively depending on the type of behaviour, and avoids unexpected side effects in the routing matrix.  Maybe it will all work out as simply and intuitively; it might require playing with an initial prototype to see if the interactions feel natural and consistent.

### 3d. A clip covers the whole behaviour
A clip on the EucDrums lane is the whole kit (all 20 patterns). You can't keep just a good hi-hat on its own. That's probably fine for v1. The old prototype could target single patterns, so "a lane can target one part" is possible later.

Also, ~40 behaviours are registered and many are clock-only (Bedge, Subclocker…). The lane picker should only list ones with something to keep, lock or mute.

**You:**

Yes.  I'm thinking that the behaviours that are allowed to be picked for lanes are almost certainly going to be those that have meaningful lock, mute, or parameter/menu controls associated with them, and that which controls are exposed is likely to be manually decided/curated, with the big hitters i mentioned before being the ones that are most likely to be included initially.

Something that I don't think we discussed is that perhaps this will mean we will need more than 8 lanes -- but i think we should be able to scroll through them using the bank select cursor buttons or something similar to access more.  But i think 8 will be plenty initially.

---

## 4. Things that already exist

- **Fader → mutation amount (your D6 idea) works today, with no new code.** EucDrums has a modulatable **"Mutation amount"**, each Turing pattern has a modulatable **"probability"** (exactly the original Turing Machine knob), and each pattern's **"locked"** is a parameter too. MIDI-learn a fader to them. Later, a lane could suggest these as default mappings.
- **Scenes ≈ song sections.** A song section already holds the chord grids (both chords per bar; the second grid looks like it's saved now), length, bars per phrase and time signature, and it's queued to change at the end of the phrase. **Key/scale** (Conductor) and **tempo** are global. So "Scene = song section + optional key, scale, tempo" is a modest extension of the arranger, not a new system. This matches your D10 view.

**You:**

---

## 5. APC40 corrections

- **Activator** is the **numbered button** (1–8) on each strip: track on/off in Ableton, a single-colour LED. It's the natural **mute** button.
- **A/B** is a *separate* button (crossfader assign, three states: off/yellow/orange). That's the free one, and it fits your D5 "two sets of values" idea.
- Strip layout per track: Record Arm, Solo, Activator (number), Track Select, A/B, plus Clip Stop under the grid.

### Checked against the protocol PDF (v1.2)

- **Clip pads and Scene Launch buttons are RGB.** Velocity = one of 128 palette colours. The MIDI channel picks the effect:
  - **0** = solid (the "primary" colour);
  - **1–5** = flash once;
  - **6–10** = pulse;
  - **11–15** = blink.

  Each effect runs at 1/24, 1/16, 1/8, 1/4 or 1/2, and shows a *second* colour over the primary one. So a pad can be "solid red, pulsing" or "blinking green". That's plenty of states for clips: empty / stored / playing / queued / modified.
- **Your blink suspicion is confirmed.** `setClipBlink` sends palette colours 2/5/8 on channel 0, which means a solid grey/red/orange. It never blinks.
- **Scene Launch LEDs are also wrong.** They're sent on channel 1 (the library's channels are zero-based), which the APC40 reads as "flash once at 1/24" in near-black or grey. That may explain some of the odd LEDs you've seen.
- **Single-colour buttons** (Record Arm, Solo, Activator, Track Select, Clip Stop): the PDF only documents blink for **Clip Stop** (0 = off, 1 = on, 2 = blink, synced to tempo at 1/8). Whether "2 = blink" also works on Solo, Activator and Record Arm needs trying on the hardware.
- **Tempo-synced effects probably need MIDI clock.** The APC40 behaviour doesn't send the APC40 clock at the moment. That's easy to add, but should be checked on the hardware.
- **Knobs:** the device and track knobs report absolute values, and we can set their value (and ring style: single / volume / pan). Turning a knob continues from whatever we last set, so switching lane or page doesn't jump. The protocol has no touch sensing.
- **Mode:** we use Mode 1 (the APC40 draws the rings itself, but we can override them). Mode 2 gives us control of every LED. In Mode 0 the APC40 banks the device knobs by Track Select itself. We don't want that, but it confirms that "device knobs follow the selected track" is the intended hardware design.

**You:**

Great.  Also occurs to me that the variety of colours/blinking options gives us a lot of flexibility for conveying different clip states and behaviours visually, which should help make the interface more intuitive and informative for the user - and also useful for the future routing matrix, as it can provide immediate visual feedback on the status and interactions of different lanes and clips.

---

## 6. D5: two value sets per pad

Nice idea, but it adds a concept to every pad.

**Simpler start:**
- **Shift + active pad** = commit your tweaks into it.
- **Press an empty pad while a clip is active** = save as a new clip.

Then add A/B per pad later if you still want it.

**You:**

---

## 7. Build order

Your order: remove → lane assignment → persist assignments → behaviours expose controls → lock → clips → scenes.

- **Persisting assignments early:** agreed, good reasoning.
- **"Behaviours expose controls"** (lane remote control, job B above) is the biggest and most open-ended step. It's a whole system in itself.

**Suggestion:** do **lock** and **mute/solo** before it. They need only a tiny per-behaviour hook and prove the whole lane model end to end. When you do get to remote control, start with **one page for one behaviour** (EucDrums: 4 densities, mutation amount, seed lock…).

**You:**

Sounds good.

---

## 8. Small things

- **Formatting guidelines:** your principles mention "my documented code formatting guidelines", but I couldn't find them in any of the repos. Where do they live?
- **Hierarchy (System > Project > Scenes > Clips):** fits, with one nuance. With D2 = a, clips live in the project's grid and *rows* line up with scenes, rather than scenes "owning" clips.
- **"Chords from one good bit, key from another":** works naturally if each scene setting (chords, key, scale, tempo) is optional ("leave as is").

**You:**

Formatting guidelines shared with you in chat.

