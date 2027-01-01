#pragma once

// Ways back to an older version of a saved project. Main loop only: the SD card holds the loop up.
//
// Every save over a project keeps the version it replaces, in project<N>/previous: its settings, name,
// clips and scene modulation. Only the last one is kept. Restoring swaps the two, so restoring again
// undoes it. (Snapshots and loops aren't in it: saving a project doesn't change them.)
//
// A backup is a whole copy, made when asked for, under an unused project number.

// Around a save over project_number: begin before anything is written, finish once project.txt has been
// saved but before the clips and modulation are. Call finish only if begin returned true.
bool begin_keeping_previous(int project_number);
void finish_keeping_previous(int project_number);

// Swaps a project's files with the previous version's. Files only: load the project afterwards.
bool restore_previous_project(int project_number);

// Prints the lines that differ between a project's settings and modulation files and the previous
// version's. For checking a save: tweak nothing, save in two different scenes, and nothing should differ.
void print_project_differences(int project_number);

// Copies one file on the SD card. Fails if `to` already exists.
bool copy_sd_file(const char* from, const char* to);

// A path in the version that the last save replaced: project<N>/previous/<name>
void previous_version_path(char* path, size_t size, int project_number, const char* name);

// Copies a saved project's files to an unused project number, named "<name> bak". It's then a project
// like any other: it's in the list, and loading it brings the old version back.
// Copies what's on the SD card, not unsaved changes.
// Returns the copy's project number, or -1 if it couldn't be made.
int backup_project(int project_number);
