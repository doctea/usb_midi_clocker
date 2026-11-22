import importlib.util
import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
FOUNDLING = ROOT.parent / "my_libraries" / "foundling"


def method(text, marker):
    start = text.index(marker)
    body = text.index("{", start)
    depth = 1
    for end in range(body + 1, len(text)):
        if text[end] == "{":
            depth += 1
        elif text[end] == "}":
            depth -= 1
            if depth == 0:
                return text[start:end + 1]
    raise RuntimeError(f"Unclosed production method: {marker}")


def main():
    spec = importlib.util.spec_from_file_location(
        "foundling_serial_fixture", FOUNDLING / "test" / "serial_output_host_test.py"
    )
    fixture = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(fixture)
    manager = (ROOT / "include" / "midi" / "midi_mapper_matrix_manager.h").read_text()
    restart = (ROOT / "src" / "usb" / "multi_usb_handlers.cpp").read_text()
    serial = (ROOT / "include" / "behaviours" / "behaviour_base_serial.h").read_text()
    source = r'''
#include <cassert>
#define PICO_RP2040 1
#define USE_TINYUSB
#define ENABLE_SERIAL_OUTPUT_QUEUE
#define F(text) text
#include "shared_debug.h"
FakeSerial Serial;
uint32_t test_time = 0;
unsigned test_core = 0, test_exception = 0;
using target_id_t = int;
enum class MIDINoteTraceKind { PANIC_CHANNEL };
struct Wrapper {
    bool always_force_stop_all = false;
    uint8_t default_channel = 1;
    const char* label = "mock-midi-output";
    unsigned stops = 0;
    void stop_all_notes(bool) { ++stops; }
    void force_stop_all_notes_on_channel(uint8_t) { ++stops; }
};
struct Target { Wrapper* wrapper; };
#define NUM_REGISTERED_TARGETS targets_count
struct Matrix {
    bool debug = false;
    int targets_count = 50;
    Wrapper wrappers[50];
    Target targets[50];
    Matrix() {
        for (int i = 0; i < targets_count; ++i) targets[i].wrapper = &wrappers[i];
    }
    void release_connection_notes(int, int, bool = false, uint32_t* = nullptr) {}
    void trace_note(MIDINoteTraceKind, int, int, int, int, int, int) {}
''' + method(manager, "void stop_all_notes_for_target(") + "\n" + method(
        manager, "void stop_all_notes(bool"
    ) + r'''
} matrix;
static Matrix* midi_matrix_manager = &matrix;
struct Behaviours {
    unsigned restarts = 0, releases = 0;
    void release_outputs() { ++releases; }
    void on_restart() { ++restarts; Serial_printf("Bedge restart reached\n"); }
} behaviours;
static Behaviours* behaviour_manager = &behaviours;
struct Gates { void stop_all_gates() {} } gates;
static Gates* gate_manager = &gates;
static int last_processed_tick = 123;
static void set_restart_on_next_bar(bool) {}
static void clock_reset() {}
''' + method(restart, "static void release_generated_outputs()") + "\n" + method(
        restart, "void global_on_restart()"
    ) + r'''
namespace midi { enum MidiType { Clock = 0xF8, Start = 0xFA, Stop = 0xFC }; }
struct MIDITransport {
    std::vector<midi::MidiType> sent;
    void sendRealTime(midi::MidiType message) { sent.push_back(message); }
};
struct RealtimeBase { virtual void actualSendRealTime(uint8_t) {} };
struct SerialBehaviour : RealtimeBase {
    bool debug = false, connected = true;
    uint32_t debug_clock_messages = 0;
    int output_midi_number = 2;
    MIDITransport* output_device = nullptr;
    bool is_connected() { return connected; }
    const char* get_label() { return "Bedge"; }
''' + method(serial, "virtual void actualSendRealTime(") + r'''
};
int main() {
    auto& output = foundling::serial_output();
    output.begin();
    test_exception = 16;
    global_on_restart();
    assert(behaviours.restarts == 1 && behaviours.releases == 1);
    assert(last_processed_tick == -1);
    for (const auto& wrapper : matrix.wrappers) assert(wrapper.stops == 1);
    assert(output.stats().dropped_bytes == 0);
    test_exception = 0;
    output.drain(output.QUEUE_CAPACITY);
    assert(Serial.data.find("stop_all_notes on 50 targets") != std::string::npos);
    assert(Serial.data.find("Bedge restart reached") != std::string::npos);
    assert(Serial.data.find("target_id=") == std::string::npos);
    Serial.data.clear();
    matrix.debug = true;
    matrix.targets_count = 2;
    matrix.stop_all_notes();
    output.drain(output.QUEUE_CAPACITY);
    assert(Serial.data.find("stop_all_notes on target_id=0") != std::string::npos);
    assert(Serial.data.find("stop_all_notes_for_target on target_id=1") != std::string::npos);
    assert(matrix.wrappers[0].stops == 2 && matrix.wrappers[1].stops == 2);
    for (int i = 2; i < 50; ++i) assert(matrix.wrappers[i].stops == 1);
    Serial.data.clear();
    MIDITransport transport;
    SerialBehaviour bedge;
    bedge.output_device = &transport;
    bedge.actualSendRealTime(midi::Clock);
    output.drain();
    assert(Serial.data.empty() && transport.sent.size() == 1);
    transport.sent.clear();
    bedge.debug = true;
    test_exception = 16;
    bedge.actualSendRealTime(midi::Stop);
    bedge.actualSendRealTime(midi::Start);
    for (int i = 0; i < 48; ++i) bedge.actualSendRealTime(midi::Clock);
    assert(transport.sent.size() == 50);
    assert(transport.sent[0] == midi::Stop && transport.sent[1] == midi::Start);
    for (size_t i = 2; i < transport.sent.size(); ++i) assert(transport.sent[i] == midi::Clock);
    assert(output.stats().dropped_bytes == 0);
    test_exception = 0;
    output.drain(output.QUEUE_CAPACITY);
    assert(Serial.data.find("DIN port=3 realtime=FC submitted") != std::string::npos);
    assert(Serial.data.find("DIN port=3 realtime=FA submitted") != std::string::npos);
    assert(Serial.data.find("Clock F8 submitted count=1\n") != std::string::npos);
    assert(Serial.data.find("Clock F8 submitted count=24\n") != std::string::npos);
    assert(Serial.data.find("Clock F8 submitted count=48\n") != std::string::npos);
    assert(Serial.data.find("count=2\n") == std::string::npos);
    Serial.data.clear();
    bedge.output_device = nullptr;
    bedge.actualSendRealTime(midi::Start);
    output.drain();
    assert(transport.sent.size() == 50);
    assert(Serial.data.find("realtime=FA skipped") != std::string::npos);
    std::puts("Restart diagnostics survive 50-target ISR cleanup; debug details remain opt-in");
    std::puts("DIN realtime trace preserves FC/FA/F8 submission and bounds clock logging");
}
'''
    with tempfile.TemporaryDirectory(prefix="restart-serial-") as directory:
        root = Path(directory)
        (root / "Arduino.h").write_text(fixture.ARDUINO, encoding="utf-8")
        (root / "test.cpp").write_text(source, encoding="utf-8")
        (root / "pico").mkdir()
        (root / "pico" / "critical_section.h").write_text(
            "struct critical_section_t {};\n"
            "inline void critical_section_init(critical_section_t*) {}\n"
            "inline void critical_section_deinit(critical_section_t*) {}\n"
            "inline void critical_section_enter_blocking(critical_section_t*) {}\n"
            "inline void critical_section_exit(critical_section_t*) {}\n", encoding="utf-8"
        )
        (root / "pico" / "platform.h").write_text(
            "extern unsigned test_core, test_exception;\n"
            "inline unsigned get_core_num() { return test_core; }\n"
            "inline unsigned __get_current_exception() { return test_exception; }\n",
            encoding="utf-8"
        )
        include = FOUNDLING / "include"
        if os.name == "nt":
            vcvars = os.environ.get(
                "VCVARS64",
                r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
            )
            command = (
                f'call "{vcvars}" >nul && cl /nologo /std:c++14 /EHsc /W4 /WX '
                f'/I"{root}" /I"{include}" test.cpp /Fe:test.exe && test.exe'
            )
            subprocess.run(
                f'"{os.environ["COMSPEC"]}" /d /s /c "{command}"', cwd=root, check=True
            )
        else:
            subprocess.run([
                "g++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                f"-I{root}", f"-I{include}", str(root / "test.cpp"), "-o", str(root / "test")
            ], check=True)
            subprocess.run([str(root / "test")], check=True)


if __name__ == "__main__":
    main()
