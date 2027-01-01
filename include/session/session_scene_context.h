#pragma once

// Scenes' modulation: each scene (song section) can keep modulation that differs from the project's.
// Modulation is each parameter's slots (what modulates it, and how much) and its range.
//
//   Shift + Scene Launch            store: the scene keeps how modulation differs from the project now
//   hold Clip Stop + Scene Launch   clear: the scene forgets its modulation (the sound doesn't change)
//   a new scene starts              modulation goes back to the project's, then that scene's applies;
//                                   with Record lit, what's playing is kept and only the scene's applies
//   the playing scene is relaunched the same, so tweaks are undone; with Record lit, nothing changes
//
// The playing scene's button pulses while modulation differs from what's stored (the project's, with
// the scene's on top). Saving can make tweaks that aren't stored in a scene the project's own, but never
// what a scene put there, including earlier scenes' modulation kept by Record.
// Files: project<N>/modulation/project.txt and scene<M>.txt. Memory comes from the clips' pool.
//
// All of it runs in the main loop: the controllers only ask (session_scene_request_*).

#include "Config.h"

#if defined(ENABLE_SESSION) && defined(ENABLE_PROGRESSION)

#include <stdint.h>
#include <stddef.h>

#define SESSION_SCENE_CONTEXTS

#define FILEPATH_MODULATION_FOLDER_FORMAT	"project%i/modulation"
#define FILEPATH_MODULATION_PROJECT_FORMAT	"project%i/modulation/project.txt"
#define FILEPATH_MODULATION_SCENE_FORMAT	"project%i/modulation/scene%i.txt"

// From the controllers' callbacks: done in the next session_scene_context_loop()
void session_scene_request_store(int8_t section);
void session_scene_request_clear(int8_t section);

// From the clock interrupt: a queued section has just started, maybe the one already playing
void session_scene_launched(int8_t section);

// Main loop only
void session_scene_context_loop();
bool session_scene_store(int8_t section);
bool session_scene_clear(int8_t section);
size_t session_scene_setting_count(int8_t section);		// how many modulation settings it changes
bool session_scene_unstored();				// the playing scene's button pulses
uint16_t session_scene_tweak_count();		// settings in neither the project nor a scene playing now
int8_t session_scene_applied();				// the scene whose modulation is applied, or -1
void session_scene_print_info(int8_t section);

// With the project: its save and load call these next to the clips'. keep_tweaks: tweaks become the
// project's own; otherwise the files don't have them, and what's playing doesn't change.
bool session_scenes_save(int project_number, bool keep_tweaks);
bool session_scenes_load(int project_number);

#endif
