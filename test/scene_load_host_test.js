const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawnSync } = require('child_process');

const root = path.resolve(__dirname, '..');
const libraries = path.resolve(root, '../my_libraries');
const storage = fs.readFileSync(path.join(root, 'src/storage.cpp'), 'utf8');
const tickHandlerEntry = fs.readFileSync(path.join(root, 'src/main.cpp'), 'utf8')
    .match(/void do_tick\(uint32_t in_ticks\) \{[\s\S]*?(?=  static uint32_t last_processed_tick)/)[0];
const arenaCode = storage.match(/alignas\(std::max_align_t\) EXTMEM static char scene_stage_pool[\s\S]*?(?=\n#endif\n\n\/\*\*)/)[0];
const loadCode = storage.match(/bool load_scene\(int project_number, uint8_t scene_number, savestate \*output, bool debug\) \{[\s\S]*?(?=\/\*bool copy_directory)/)[0]
    .replace(/\s*messages_log_add\(String\("Loading snapshot "\) \+ String\(scene_number\)\);/, '');
const temporary = fs.mkdtempSync(path.join(os.tmpdir(), 'scene-load-host-'));

const source = `
#include <cassert>
#include <cstddef>
#include <string>
#include "saveloadlib.h"
#include "saveload_settings.h"
#define ENABLE_SD
#define ENABLE_SESSION
#define EXTMEM
#define SCENE_CHANGESET_ARENA_SIZE (512 * 1024)
#define ATOMIC_BLOCK(mode) if (true)
SerialStub Serial;
const char* warning_label = "";
char linebuf[SL_MAX_LINE];
ISaveableSettingHost* SL_ROOT = nullptr;
SL_ArenaBase* sl_setting_arena = nullptr;
char sl_seg_pool[SL_SEG_POOL_SIZE], sl_label_pool[SL_LABEL_POOL_SIZE];
uint16_t sl_seg_pool_used = 0, sl_label_pool_used = 0;
static std::string file_contents;
static bool file_exists = true, file_complete = true;
bool SL_ChangeSet::stage_file(const char*) {
    if (!file_exists) return false;
    return stage_buffer(file_contents.c_str()) && file_complete;
}
struct Host : SHStorage<0, 1> {
    int value = 3, notifications = 0;
    bool (*tick_check)() = nullptr;
    bool tick_observed = false;
    LSaveableSetting<int> setting{"value", "", &value, [this](int next) {
        value = next;
        if (tick_check) tick_observed = tick_check();
    }};
    Host() { set_path_segment("single"); register_setting(&setting, SL_SCOPE_SCENE); }
    void on_after_load() override { ++notifications; }
};
struct SessionStub {
    int invalidations = 0;
    void invalidate_baseline() { ++invalidations; }
} session_controller;
static int baseline_accepts = 0;
void session_accept_loaded_state() { ++baseline_accepts; }
uint32_t micros() { static uint32_t clock = 0; return ++clock; }
struct savestate {};
namespace storage {
static bool global_load_lock = false;
char* get_scene_filename(int, uint8_t) { static char name[] = "scene"; return name; }
void update_scene_filename(const String&) {}
${arenaCode}
${loadCode}
}
static bool playing = true;
static unsigned processed_ticks = 0;
${tickHandlerEntry}
    ++processed_ticks;
}
static bool tick_during_write() {
    const unsigned before = processed_ticks;
    do_tick(before);
    return processed_ticks == before + 1;
}
int main() {
    Host host;
    SL_ROOT = &host;
    host.tick_check = tick_during_write;
    file_contents = "missing=1\\nsingle~value=55\\n";
    assert(!storage::load_scene(1, 0, nullptr, false));
    assert(host.value == 55 && storage::scene_undo.size() == 1 && host.tick_observed);
    assert(session_controller.invalidations == 1 && baseline_accepts == 1);
    host.tick_observed = false;
    assert(storage::undo_last_scene_load());
    assert(host.value == 3 && baseline_accepts == 2 && storage::scene_undo.size() == 0 && host.tick_observed);

    file_contents = "single~value=17\\n";
    for (int iteration = 0; iteration < 20; ++iteration) {
        host.value = 3;
        assert(storage::load_scene(1, 0, nullptr, false));
        assert(host.value == 17 && storage::scene_undo.size() == 1);
        assert(storage::scene_stage_arena.bytes_used() < 1024);
        assert(storage::scene_undo_arena.bytes_used() < 1024);
    }
    file_exists = false;
    assert(!storage::load_scene(1, 0, nullptr, false));
    assert(storage::scene_undo.size() == 1);
    assert(storage::undo_last_scene_load() && host.value == 3);

    file_exists = true;
    file_complete = false;
    file_contents = "single~value=22\\n";
    const int accepted_before = baseline_accepts;
    assert(!storage::load_scene(1, 0, nullptr, false));
    assert(host.value == 22 && baseline_accepts == accepted_before + 1);
    assert(storage::undo_last_scene_load() && host.value == 3);

    file_complete = true;
    file_contents.clear();
    for (int index = 0; index < 1963; ++index) file_contents += "single~value=42\\n";
    assert(storage::load_scene(1, 0, nullptr, false));
    assert(host.value == 42 && storage::staged_scene.size() == 1963);
    assert(storage::scene_stage_arena.bytes_used() <= storage::scene_stage_arena.bytes_capacity());
    assert(storage::undo_last_scene_load() && host.value == 3);

    file_contents.clear();
    for (int index = 0; index < 20000; ++index) file_contents += "single~value=31\\n";
    const int accepted_before_exhaustion = baseline_accepts;
    assert(!storage::load_scene(1, 0, nullptr, false));
    assert(host.value == 31 && storage::staged_scene.size() > 0);
    assert(storage::staged_scene.size() < 20000);
    assert(baseline_accepts == accepted_before_exhaustion + 1);
    assert(storage::undo_last_scene_load() && host.value == 3);
}
`;

const tinyUndoMain = `int main() {
    Host host;
    SL_ROOT = &host;
    file_contents = "single~value=71\\n";
    assert(storage::load_scene(1, 0, nullptr, false));
    assert(host.value == 71 && storage::scene_undo.size() == 0);
    assert(storage::scene_undo_arena.bytes_used() == 0);
    assert(!storage::undo_last_scene_load() && host.value == 71);
}`;

try {
    const cpp = path.join(temporary, 'test.cpp');
    const binary = path.join(temporary, process.platform === 'win32' ? 'test.exe' : 'test');
    fs.writeFileSync(cpp, source);
    const includes = [path.join(libraries, 'saveloadlib/test/native/stubs'),
        path.join(libraries, 'saveloadlib/include'), path.join(libraries, 'foundling/include')];
    const compile = spawnSync(process.env.CXX || 'g++', ['-std=c++14', '-fsanitize=undefined',
        ...includes.map(directory => '-I' + directory), cpp, '-o', binary], { stdio: 'inherit' });
    if (compile.error || compile.status !== 0) throw compile.error || new Error('Scene load compilation failed');
    const run = spawnSync(binary, [], { stdio: 'inherit' });
    if (run.error || run.status !== 0) throw run.error || new Error('Scene load test failed');
    const tinyUndoSource = source
        .replace('scene_undo_pool[SCENE_CHANGESET_ARENA_SIZE]', 'scene_undo_pool[1]')
        .replace(/int main\(\) \{[\s\S]*$/, tinyUndoMain);
    fs.writeFileSync(cpp, tinyUndoSource);
    const tinyCompile = spawnSync(process.env.CXX || 'g++', ['-std=c++14', '-fsanitize=undefined',
        ...includes.map(directory => '-I' + directory), cpp, '-o', binary], { stdio: 'inherit' });
    if (tinyCompile.error || tinyCompile.status !== 0) throw tinyCompile.error || new Error('Tiny undo compilation failed');
    const tinyRun = spawnSync(binary, [], { stdio: 'inherit' });
    if (tinyRun.error || tinyRun.status !== 0) throw tinyRun.error || new Error('Tiny undo test failed');
    console.log('Scene arena reuse, exhaustion, partial load, baseline and undo checks passed.');
} finally {
    fs.rmSync(temporary, { recursive: true, force: true });
}