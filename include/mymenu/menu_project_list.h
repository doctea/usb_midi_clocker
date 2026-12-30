#pragma once

// The project list on the Project page: one row per saved project (number and
// name, or last-saved date if it has no name). Choosing a project offers Load and
// Save over, each with a confirm step, and New random name.
//
// The save items sit beside it. Every save that writes the whole project asks first
// and, if lanes have tweaks not yet stored in their pads, offers to store them.

class MenuItem;

MenuItem *make_project_list_menu_item();

// the loaded project, to its own number
MenuItem *make_save_everything_menu_item();

// to the lowest unused number, as a new song with a new name
MenuItem *make_save_new_song_menu_item();

// a new song at the lowest unused number, from the startup settings, with no clips
MenuItem *make_new_empty_song_menu_item();

// the same, with a randomised chord progression in every section
MenuItem *make_new_randomised_song_menu_item();
