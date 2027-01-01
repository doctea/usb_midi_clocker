"""Host regressions for Ali keypad bounce filtering and unaffected inputs."""

import os
from pathlib import Path
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
MYMENU_INCLUDE = ROOT.parent / "my_libraries" / "mymenu" / "include"
header = (ROOT / "include" / "input_ali_controller.h").read_text()
defines = header[header.index("#define KEYD_TAB"):header.index("extern USBHost Usb;")]
state = header[header.index("MenuBackHoldTracker ali_back;"):header.index("void OnPress(int key)")]
press_start = header.index("void OnPress(int key)")
# Only the active controller mapping; the typing-keyboard code below is unreachable.
press_end = header.index("\n        return;\n\n        ATOMIC_BLOCK", press_start)
press = header[press_start:press_end] + "\n}\n"
source = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>
#define ENABLE_TAPTEMPO
#define Debug_printf(...) ((void)0)
#include "menu_button_hold.h"
constexpr int KEYD_UP = 1001, KEYD_DOWN = 1002, KEYD_LEFT = 1003;
uint32_t test_time = 0;
uint32_t millis() { return test_time; }
struct SerialMock {
    template<class... Args> void printf(const char*, Args...) {}
} Serial;
struct Keyboard {
    uint8_t modifiers = 0;
    uint8_t getModifiers() { return modifiers; }
} keyboard1;
struct Keypress { int key; uint8_t modifiers; };
struct Queue {
    std::vector<Keypress> events;
    void push(Keypress event) { events.push_back(event); }
} queue;
Queue* keyboard_queue = &queue;
struct Tapper {
    unsigned taps = 0;
    void clock_tempo_tap() { ++taps; }
} tapper_instance;
Tapper* tapper = &tapper_instance;
bool held = false;
''' + defines + state + press + r'''
int main() {
    // The initial press must work even at millis() == 0.
    OnPress(KEYPAD_A_3);
    assert(queue.events.size() == 1 && queue.events.back().key == '~');
    OnRelease(KEYPAD_A_3);
    queue.events.clear();

    // Replay the observed press/release/press/release sequence.
    test_time = 121067;
    OnPress(KEYPAD_A_3);
    test_time = 121084;
    OnRelease(KEYPAD_A_3);
    test_time = 121091;
    OnPress(KEYPAD_A_3);
    test_time = 121153;
    OnRelease(KEYPAD_A_3);
    assert(queue.events.size() == 1 && queue.events.back().key == '~');
    test_time = 121154;
    OnPress(KEYPAD_A_3);
    assert(queue.events.size() == 2);
    queue.events.clear();

    // Lockout is per button, preserves modifiers, and ends exactly at 30 ms.
    test_time = 200000;
    keyboard1.modifiers = 2;
    OnPress(KEYPAD_A_2);
    OnPress(KEYPAD_B_1);
    assert(queue.events.size() == 2 && queue.events[0].modifiers == 2);
    test_time += 29;
    OnPress(KEYPAD_A_2);
    assert(queue.events.size() == 2);
    ++test_time;
    OnPress(KEYPAD_A_2);
    assert(queue.events.size() == 3);
    queue.events.clear();

    // Unsigned elapsed time also handles millis() wrapping.
    test_time = UINT32_MAX - 10;
    OnPress(KEYPAD_A_4);
    test_time = 10;
    OnPress(KEYPAD_A_4);
    assert(queue.events.size() == 1);
    test_time = 19;
    OnPress(KEYPAD_A_4);
    assert(queue.events.size() == 2);
    queue.events.clear();

    // Knob clicks are filtered independently; rapid rotation is not.
    test_time = 300000;
    OnPress(KNOB_BIG_CLICK);
    OnPress(KNOB_SMALL_2_CLICK);
    ++test_time;
    OnPress(KNOB_BIG_CLICK);
    OnPress(KNOB_SMALL_2_CLICK);
    assert(queue.events.size() == 2);
    for (int key : {KNOB_BIG_LEFT, KNOB_BIG_RIGHT, KNOB_SMALL_2_LEFT, KNOB_SMALL_2_RIGHT}) {
        OnPress(key);
        OnPress(key);
    }
    assert(queue.events.size() == 10);
    OnPress(KEYPAD_C_1);
    OnPress(KEYPAD_C_1);
    assert(tapper->taps == 2 && queue.events.size() == 10);
    queue.events.clear();

    // Back acts like the panel's: short on release; bounced press/release are ignored.
    test_time = 400000;
    OnPress(KEYPAD_C_4);
    test_time += 20;
    OnPress(KEYPAD_C_4);            // bounced press: rejected, hold timer not restarted
    OnRelease(KEYPAD_C_4);          // bounced release inside the window: ignored
    assert(queue.events.empty() && ali_back.is_down());
    test_time += 60;
    OnRelease(KEYPAD_C_4);          // real release after 80 ms: one short Back
    assert(queue.events.size() == 1 && queue.events.back().key == KEYD_LEFT && !ali_back.is_down());
    queue.events.clear();

    // Long press fires once while held (process_key_buffer polls), release adds nothing.
    test_time = 500000;
    OnPress(KEYPAD_C_4);
    assert(!ali_back.poll(test_time + 200));
    assert(ali_back.poll(test_time + 300) && !ali_back.poll(test_time + 350));
    test_time += 400;
    OnRelease(KEYPAD_C_4);
    assert(queue.events.empty());
    // ...or, if the loop stalled through the hold, on release instead (never both).
    test_time = 600000;
    OnPress(KEYPAD_C_4);
    test_time += 400;
    OnRelease(KEYPAD_C_4);
    assert(queue.events.size() == 1 && queue.events.back().key == KEYD_MENU_BACK_LONG);
    queue.events.clear();

    // Knob click is the encoder push: press then release, in order; release bounce ignored.
    test_time = 700000;
    OnRelease(KNOB_BIG_CLICK);      // the clicks pressed in the rotation section above
    OnRelease(KNOB_SMALL_2_CLICK);
    queue.events.clear();
    test_time += 1000;
    OnPress(KNOB_BIG_CLICK);
    test_time += 10;
    OnRelease(KNOB_BIG_CLICK);
    test_time += 200;
    OnRelease(KNOB_BIG_CLICK);
    assert(queue.events.size() == 2 && queue.events[0].key == KEYD_ENTER
           && queue.events[1].key == (KEYD_ENTER | KEY_RELEASED_FLAG));
    queue.events.clear();
    // a release lost to the filter (sub-30 ms tap) is closed before the next press
    test_time = 800000;
    OnPress(KNOB_BIG_CLICK);
    test_time += 5;
    OnRelease(KNOB_BIG_CLICK);
    test_time += 100;
    OnPress(KNOB_BIG_CLICK);
    assert(queue.events.size() == 3 && queue.events[1].key == (KEYD_ENTER | KEY_RELEASED_FLAG));
    std::puts("Ali keypad regression passed: recorded bounce, 30 ms boundary, per-button isolation, rollover, clicks, rotation, tap tempo, Back short/long and push press/release");
}
'''

with tempfile.TemporaryDirectory(prefix="ali-controller-") as directory:
    root = Path(directory)
    (root / "test.cpp").write_text(source)
    if os.name == "nt":
        vcvars = os.environ.get(
            "VCVARS64",
            r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat",
        )
        if not Path(vcvars).is_file():
            raise RuntimeError("Host C++ tools missing; set VCVARS64 to vcvars64.bat")
        command = (
            f'call "{vcvars}" >nul && cl /nologo /std:c++14 /EHsc /W4 /WX '
            f'/I "{MYMENU_INCLUDE}" test.cpp /Fe:test.exe && test.exe'
        )
        subprocess.run(
            f'"{os.environ["COMSPEC"]}" /d /s /c "{command}"', cwd=root, check=True
        )
    else:
        compiler = shlex.split(os.environ.get("CXX", "g++"))
        subprocess.run(
            compiler + ["-std=c++11", "-Wall", "-Wextra", "-Werror", "-I", str(MYMENU_INCLUDE),
                        str(root / "test.cpp"), "-o", str(root / "test")],
            check=True,
        )
        subprocess.run([str(root / "test")], check=True)
