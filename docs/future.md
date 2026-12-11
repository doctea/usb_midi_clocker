# Notes and plans for future improvements

## Saveloadlib serialisation and recall

We could consider using more efficient serialization formats: I imagine that we could significantly reduce raw file sizes and improve read/write performance by doing something simple like making a hash table of keys/parts of paths that is saved in the file header, and then replacing the full paths in the rest of the file with references to the hash table.
This would allow us to avoid repeatedly storing long strings and could speed up both saving and loading, especially for large files with many repeated paths.  Maybe even switching to a JSON style format would reduce the raw string overhead and could make the files easier to work with, although we must consider the trade-offs in terms of parsing performance, RAM use, and complexity.

Keeping the format human-readable and easy to debug is important, so we should balance efficiency improvements with maintainability. We could, for instance, use a compact representation internally while still providing a way to export or view the data in a more readable form for debugging and verification purposes.

## Foundling console debug

We could implement a console command system that can be shared between projects and subsystems, allowing a unified way to add console commands, and have those commands handle arguments in a simpler and cleaner manner.

We would not want to compromise RAM and performance for the sake of adding a more complex console system. Therefore, any implementation should be lightweight, efficient, and carefully designed to minimize overhead while still providing the desired functionality and making it straightforward to use and extend.

## Flash message improvements

When we flash bank knob positions on lane/bank switch, we could show the current value of each knob using a visual representation, such as a bar under each knob label, indicating the knob's position within its range. This would provide immediate visual feedback to the user about the current state of each knob, making it easier to understand and adjust settings quickly, while taking up little space.

## Session improvements

If there is no dedicated Session settings page, we could consider creating one that consolidates all session-related controls and settings in a single location. This would make it easier for users to access and manage session parameters without having to navigate through multiple pages, improving the overall user experience and workflow efficiency.

**Done** (b88e483; repeated presses cycle through the bank's pages, then back; Shift + Session goes straight back): However, thinking that having something like the Session button taking the user directly to the current lane or bank's page would improve navigation and make it quicker for users to access the relevant controls without having to manually locate the page each time.  Pressing Session while already on that should probably quickjump back to the previous page.

**Done** (b88e483): Changing lanes should probably open the same bank up that was previously open within that lane, maintaining the user's context and reducing the need to manually reselect the bank after switching lanes.

We should definitely look into whether we can make the device knob popup display larger and more readable, providing better visual feedback for the user when switching lanes/banks.

# FIXES

- Turning knobs for modulation/euclidian etc doesn't update immediately if clock isn't running... maybe we should continue updating the values and feedback when the clock is stopped, so that users get immediate visual feedback regardless of the clock state.

- Drum Output controls say "already on this page" when quickjump attempted; should instead jump to the relevant Drum Output page or section, ensuring that the user is taken directly to the appropriate controls rather than being blocked by the "already on this page" message; or maybe we should jump back to the pattern page that has that drum output as its target, providing a more intuitive navigation experience, altho this is potentially problematic since multiple patterns could point at a single output

# Knob improvements

- Step controls (eg Turing Machine) should have a detent around where the phrase length is, and maybe multiples of that too, to make it easier to lock in specific step positions accurately.

- Knobs should provide visual feedback when they are at key positions, such as the start or end of their range, or at commonly used values, to help users quickly identify important settings without having to look closely at the exact value.


# Project Management / scenes

- Reset all settings to baseline when changing project/scene etc?  So that users start with a clean slate and avoid unintended carryover of settings from previous projects or scenes.  (Possibly make this optional or configurable to suit different user workflows)
- Queued project switching: make able to switch on phrases, so that the transition occurs seamlessly at the start of the next phrase rather than immediately, allowing for more precise timing and avoiding abrupt changes during playback.
- Consider adding a visual indicator for queued project switches, so that users can easily see which project will be activated next and plan their workflow accordingly.
- Maybe do a blend/transition between the current project and the queued project, so that changes occur more smoothly rather than abruptly, enhancing the user experience during project switches.

