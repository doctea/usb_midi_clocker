const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawnSync } = require('child_process');

const root = path.resolve(__dirname, '..');
const libraries = path.resolve(root, '../my_libraries');
const storage = fs.readFileSync(path.join(root, 'src/storage.cpp'), 'utf8');
const tickHandlerEntry = fs.readFileSync(path.join(root, 'src/main.cpp'), 'utf8')
    .match(/void do_tick\(uint32_t in_ticks\) \{[\s\S]*?(?=  static uint32_t last_processed_tick)/)[0];
const workspaceCode = storage.match(/EXTMEM static SL_LoadOwnerSlot scene_load_owners[\s\S]*?(?=\n#endif\n\n\/\*\*)/)[0];
const loadCode = storage.match(/bool load_scene\(int project_number, uint8_t scene_number, savestate \*output, bool debug\) \{[\s\S]*?(?=\/\*bool copy_directory)/)[0]
    .replace(/\s*messages_log_add\(String\("Loading snapshot "\) \+ String\(scene_number\)\);/, '');
const implementation = fs.readFileSync(path.join(libraries, 'saveloadlib/src/sl_file_io.cpp'), 'utf8');
const fileIoGlobals = implementation.match(/static char\*  sl_file_read_buf[\s\S]*?(?=int sl_tokenise_inplace)/)[0];
const parser = implementation.match(/int sl_tokenise_inplace\([\s\S]*?(?=bool sl_parse_line_buffer_into)/)[0];
const parseLine = implementation.match(/bool sl_parse_line_buffer_into\([\s\S]*?(?=SL_FileReadReport sl_read_file_lines)/)[0];
const fileReader = implementation.match(/SL_FileReadReport sl_read_file_lines\([\s\S]*?(?=static bool sl_load_legacy_line)/)[0];
const legacyLoaders = implementation.match(/static bool sl_load_legacy_line\([\s\S]*?(?=bool sl_load_from_linkedlist_into)/)[0];
const directLoader = implementation.match(/static void sl_apply_best_effort_line\([\s\S]*?(?=static bool sl_stage_change_line)/)[0];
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
#define FILE_READ 0
#define SCENE_LOAD_MAX_OWNERS 2048
#define ATOMIC_BLOCK(mode) if (true)
SerialStub Serial;
const char* warning_label = "";
char linebuf[SL_MAX_LINE];
ISaveableSettingHost* SL_ROOT = nullptr;
SL_ArenaBase* sl_setting_arena = nullptr;
char sl_seg_pool[SL_SEG_POOL_SIZE], sl_label_pool[SL_LABEL_POOL_SIZE];
uint16_t sl_seg_pool_used = 0, sl_label_pool_used = 0;
static std::string file_contents;
static bool file_exists = true;
static size_t read_limit = static_cast<size_t>(-1);
static char file_buffer[65536];
static char* sl_file_read_buf = file_buffer;
static size_t sl_file_read_buf_size = sizeof(file_buffer);
void sl_notify_after_load(ISaveableSettingHost* root) { root->on_after_load(); }
struct File {
    size_t offset = 0;
    explicit operator bool() const { return file_exists; }
    size_t size() const { return file_contents.size(); }
    size_t position() const { return offset; }
    size_t read(uint8_t* output, size_t count) {
        if (count > read_limit) count = read_limit;
        memcpy(output, file_contents.data(), count);
        offset += count;
        return count;
    }
    bool available() const { return offset < file_contents.size(); }
    size_t readBytesUntil(char delimiter, char* output, size_t capacity) {
        size_t count = 0;
        while (available() && count < capacity) {
            char next = file_contents[offset++];
            if (next == delimiter) break;
            output[count++] = next;
        }
        return count;
    }
    void close() {}
};
struct Storage { File open(const char*, int) { return File{}; } } SD;
${parser}
${parseLine}
${fileReader}
${legacyLoaders}
${directLoader}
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
${workspaceCode}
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
    assert(host.value == 55 && host.tick_observed && host.notifications == 1);
    assert(session_controller.invalidations == 1 && baseline_accepts == 1);

    file_contents = "single~value=17\\n";
    for (int iteration = 0; iteration < 20; ++iteration) {
        host.value = 3;
        assert(storage::load_scene(1, 0, nullptr, false));
        assert(host.value == 17);
    }
    const int invalidations_before_missing = session_controller.invalidations;
    const int accepts_before_missing = baseline_accepts;
    file_exists = false;
    assert(!storage::load_scene(1, 0, nullptr, false));
    assert(session_controller.invalidations == invalidations_before_missing && baseline_accepts == accepts_before_missing);

    file_exists = true;
    file_contents = "single~value=22\\nsingle~value=23\\n";
    read_limit = strlen("single~value=22\\n") + 1;
    const int accepted_before = baseline_accepts;
    assert(!storage::load_scene(1, 0, nullptr, false));
    assert(host.value == 22 && baseline_accepts == accepted_before + 1);
    read_limit = static_cast<size_t>(-1);

    file_contents.clear();
    for (int index = 0; index < 1963; ++index) file_contents += "single~value=42\\n";
    assert(storage::load_scene(1, 0, nullptr, false));
    assert(host.value == 42);

    file_contents.clear();
    for (int index = 0; index < 20000; ++index) file_contents += "single~value=31\\n";
    assert(storage::load_scene(1, 0, nullptr, false));
    assert(host.value == 31);
    storage::global_load_lock = true;
    assert(!storage::load_scene(1, 0, nullptr, false));
    storage::global_load_lock = false;
}
`;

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
    console.log('Scene direct loading, partial reads, baseline and tick checks passed.');
} finally {
    fs.rmSync(temporary, { recursive: true, force: true });
}