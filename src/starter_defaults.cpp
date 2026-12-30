// Starter defaults: see include/starter_defaults.h
#include "Config.h"
#include "starter_defaults.h"

#include "conductor.h"
#include "project.h"
#include "project_index.h"

#ifdef ENABLE_ARRANGER
	#include "arranger.h"
#endif
#ifdef ENABLE_SHUFFLE
	#include "sequencer/shuffle.h"
#endif
#ifdef ENABLE_FLEXIARP
	#include "behaviours/behaviour_flexiarp.h"
#endif
#ifdef ENABLE_ACID
	#include "behaviours/behaviour_acid.h"
#endif

// Nothing seeds random() at boot, so a fresh start would get the same "random" progression each
// time. The real-time clock (the PC's time in the browser) and micros() differ from one go to
// the next.
static void stir_random() {
	randomSeed((uint32_t)Teensy3Clock.get() ^ micros() ^ (uint32_t)random(0x7FFFFFFF));
}

void randomise_song_progression() {
	#ifdef ENABLE_ARRANGER
		stir_random();
		arranger->randomise_song();
	#endif
}

int start_new_randomised_song() {
	const int number = project->start_new_project();
	if (number < 0)
		return number;
	randomise_song_progression();
	// start_new_project() saved the song before it had the progression
	project->save_everything(false);
	return number;
}

// Each shuffle template becomes a swing, so turning a shuffle amount up swings straight away:
// every other 16th is pushed late. The amounts stay at 0, so nothing swings until then.
static void set_shuffle_templates_to_swing() {
	#ifdef ENABLE_SHUFFLE
		const int8_t swing[] = { 0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 0, 12 };
		for (size_t i = 0; i < shuffle_pattern_wrapper.getCount(); i++)
			shuffle_pattern_wrapper.shuffle_patterns[i]->set_steps(swing, sizeof(swing));
	#endif
}

void apply_starter_defaults() {
	#ifdef ENABLE_FLEXIARP
		if (behaviour_flexiarp != nullptr)
			behaviour_flexiarp->set_up_chord_spread();
	#endif
	#ifdef ENABLE_ACID
		if (behaviour_acid != nullptr)
			behaviour_acid->generate_all_patterns();
	#endif
	set_shuffle_templates_to_swing();
	// a chord to start on until the progression's first bar (the Conductor has none until one
	// is set), so FlexiArp spreads a chord and not the scale
	conductor->set_chord_degree(1);
	randomise_song_progression();
}

#ifdef ENABLE_STARTER_DEFAULTS
	void apply_starter_defaults_if_fresh() {
		if (project_index.count() > 0)
			return;
		apply_starter_defaults();
	}
#endif
