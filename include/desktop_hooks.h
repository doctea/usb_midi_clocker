#pragma once

// Hooks for the desktop sim and the browser build (DESKTOP_SIM): places in setup() where each can
// add what only it has. desktop/src/desktop_main.cpp and web/src/web_penfield.cpp define them.

#ifdef DESKTOP_SIM
	// After Penfield's own modulation sources are added, before the menus are built: the browser
	// adds its knobs here, so they get input pages like the other sources.
	void desktop_setup_parameter_inputs();
#endif
