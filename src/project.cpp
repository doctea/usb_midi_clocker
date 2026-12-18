#include "project.h"
//#include "storage.h"

#ifdef ENABLE_SD
    EXTMEM char project_load_buffer[PROJECT_LOAD_BUFFER_SIZE];
#endif

Project *project = new Project();

// for use by menu
void save_project_settings() {
    project->save_project_settings();
}

volatile bool global_load_lock = false;