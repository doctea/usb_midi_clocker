#pragma once

// Starter defaults: a fresh start that makes some music straight away. A FlexiArp chord spread,
// a swing in the shuffle templates, new Acid patterns, and a randomised chord progression.
//
// They're applied at start-up when there's no saved project, in builds with
// ENABLE_STARTER_DEFAULTS (the browser build has it; add it to a Teensy build to have them there).
// Without it, the Teensy starts as it always has. Each part is also a plain function, usable from
// anywhere: "New song (randomise)" in the Project menu uses randomise_song_progression().

// A new chord progression in every section of the song (the arranger)
void randomise_song_progression();

// "New song (randomise)": a new empty song with a new chord progression, saved with it.
// Returns the new song's number, or -1.
int start_new_randomised_song();

// All the starter defaults, now
void apply_starter_defaults();

#ifdef ENABLE_STARTER_DEFAULTS
	// At the end of setup(): the starter defaults, if there's no saved project to start from
	void apply_starter_defaults_if_fresh();
#endif
