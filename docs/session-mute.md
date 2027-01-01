# Mute and solo

**Mute** silences a lane. **Solo** silences everything else, while keeping
what feeds the soloed lane.

## What gets silenced

Mute and solo work on routing connections, so they cut notes, not sound
engines.

- **Muting a generator lane** (EucDrums, FlexiArp, Turing, Progression):
  its outgoing connections are silenced. What comes into it (e.g. a keyboard
  into FlexiArp) still arrives.
- **Muting a destination lane** (Neutron, Skulpt, CV outputs): its incoming
  connections are silenced, from lanes or not.
- **Solo:** while any lane is soloed, a lane's connections only play if they
  come from or go to a soloed lane.
  - Solo Neutron, and EucDrums → Neutron keeps playing; EucDrums → anything
    else stops.
  - Solo two lanes and both play.
- **Mute wins over solo:** a muted lane stays silent even if soloed.
- **Connections not on a lane** (e.g. keyboard → synth) are left alone by
  mute. Solo only silences them if their **Follow solo** setting is on (in the
  connection's routing page; off by default).
- Held notes are released when a connection is silenced.

Your own pauses (set in the routing pages) are separate: mute and solo never
change them, and unmuting never resumes a connection you paused.

## On the APC40

- **Activator** (the numbered button): mute or unmute the lane at once.
  Lit = active, off = muted.
- **Solo**, lit = soloed:
  - **tap** a lane: it's the only soloed lane, at once;
  - **tap a soloed lane:** it's un-soloed when you let go;
  - **hold one Solo and press others:** each press adds or removes that lane,
    at once. Letting go changes nothing.
- **Shift + either:** change at the next bar instead. For Solo, hold Shift on
  the first press; everything you do while holding Solo then waits for the
  bar. The light flashes until then; doing it again before the bar cancels it.
- The screen shows the lane and its behaviour, then e.g. "muted", "active",
  "soloed", "solo off", or "... at the bar".

**Also:** the Session menu page has "Selected lane mute" (Active / Muted) and
"Selected lane solo" (Off / Solo; Solo solos just that lane, like a tap).

Which lanes are muted and soloed is saved with the project.

## Console (for debugging)

- `mutes`: each lane's state, and how many connections are silenced;
- `mute <lane> [bar]`;
- `solo <lane> [bar]`: like a tap;
- `solo <lane> add [bar]`: adds or removes just that lane, like pressing it
  while holding another.

## For developers

- The rules: `include/session/lane_mute.h` (what's silenced) and
  `include/session/solo_buttons.h` (tap and hold), tested by
  `test/native/lane_mute_test.cpp` and `test/native/solo_buttons_test.cpp`.
- `SessionMutes` (`include/session/session_mutes.h`,
  `src/session/session_mutes.cpp`) keeps which lanes are muted and soloed. Its
  `loop()` (from `session_loop()`) works out every connection again when
  anything changes (mute, solo, lanes, routing), and calls the matrix's
  `set_silenced()`.
- A connection's source belongs to a lane if its owner is the lane's
  behaviour; a target, if its owner is (`get_source_owner()` /
  `get_target_owner()`). Whether a lane is a generator or destination comes
  from its `LaneCandidate` role.
- The matrix skips silenced connections just like paused ones
  (`connection_plays()`). `silenced` is not saved; `follow_solo` is saved in
  the policy as `solo=1`, only when set.
- Saved with the lanes as `muted_lanes` / `soloed_lanes` (lanes as bits).
