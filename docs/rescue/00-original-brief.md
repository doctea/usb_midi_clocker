Please plan and propose a major overhaul of functionality based on these ideas:-

- Scale back the multi-part 'song mode' that we currently have.
- At the moment, it is clunky and confusing, and I don't use it much, except for changing chord progressions via the APCMini functionality for this, which is pretty useful.
- (although a sidequest is that the prototype mode that allows for a 'secondary chord for bar' does not currently save, so we should address that along the way; but it would also be very useful to be able to have additional settings that allow more chords-per-bar).
- An idea is that instead of the full song sections that we currently have -- too many -- that we instead implement something a bit simpler and easier to understand -- something similar to 'scenes' in Ableton Live.
- Especially so since we now have basic akai mpc40mk2 support with currrently no use for the pads/clip launching.
- So, my idea is that each row is a 'Scene':
  - Thinking that Scenes can do things like set the scale, key, time signature, chord progression and tempo (and maybe a new 'halftime/doubletime' mode).
  - Moving to the next scene would be queued on next phrase, likely using the 'scene launch' button on the apc40.
  - Each Scene would have Clips (i guess 8 of them to match the apc40, although we also should avoid tieing the functionality *too* closely to the specific hardware i have).
  - Each clip would be able to do things like pause/resume/change groups of modulation and midi mappings; possibly play melodies/note loops, automation loops; kind of like 'hot launch presets'.. since a lot of our generators are generative (euclidean, turing etc), 
  - Clips (launched and synced to bar/phrases) to be used for things like launching transitions or slewing between parameter settings and such.
  - And I want to know what you think would make sense, parallels between our app and Ableton and where we could make use of it.

  The goal here is to make my system more 'jammable'; possibilities include being able to pre-generate semi-randomised scenes/clips, being able to have several different 'song sections/scenes' that we can trigger to give our jams a sense of structure and to save good bits to return to later.

  I had something of a prototype of something like this in Microlidian, where i could save turing/euclidian states that were good, and then reload them quickly; so something along those lines.

  One thought I ahad abvout this is that it might be a good use case to finally implement a way to understand what the *default* settings for a behaviour, parameter input, modulation mappings, midi mappings, etc are... and some way to choose or to save/reload only what has changed to our quicklaunch presets etc so that we can easily reset back to previous states (perhaps project load is one "default set"; sequencer load is another...

  These are potentially big questions and changes without easy answers, so let's plan and iterate on some small wins that we could implement soon, and hammer out some ideas for directions we could take this project in to make it more jammable and able to put together more coherent performances on the fly.


  seems like it would make sense to be able to pre-load scenes/clips from SD, and then apply the changes when needed?

would also be neat to have a way to easily see what a scene/project/snapshot will change.

probably useful functionality to add to saveloadlib.

pcb_go does have PSRAM -- we can rely on having that extra RAM for all versions of this nexus6 project.

i like the idea you mentioned that clips/scenes should remember how to undo themselves - that would let me jam away and change things on the fly, load a clip/scene, and then revert nicely back to where we were before.

i'm keen to hear your ideas on what good UX to support these features would be, since it could be potentially confusing in the moment to juggle saving new clips, etc..

great. also for consideration, maybe a quick win: a way to quickly lock/unlock lanes - for example when we get a good euclidean set or turing melody, we want to be able to lock and unlock it quickly (and see that it is locked on the apc etc)