#pragma once

// The project list on the Project page: one row per saved project (number and
// name, or last-saved date if it has no name), plus a row to save everything to a
// new project number. Choosing a project offers Load and Save over, each with a
// confirm step, and New random name.

class MenuItem;

MenuItem *make_project_list_menu_item();
