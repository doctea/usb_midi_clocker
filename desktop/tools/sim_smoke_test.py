"""Desktop sim smoke test: boot, viewer frames, panel input, save -> restart -> load.

Build first (pio run -e desktop), then, with the remote viewer's requirements installed
(../my_libraries/mymenu/remote_viewer/requirements.txt):

    python desktop/tools/sim_smoke_test.py

Uses a fresh temporary SD folder and port 7787, so it won't touch sd_card_files or a sim
already running on 7777.  Exits non-zero on the first failed check.
"""
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

CLOCKER = Path(__file__).resolve().parents[2]
EXE = CLOCKER / ".pio/build/desktop/firmware_desktop.exe"
sys.path.insert(0, str(CLOCKER.parent / "my_libraries/mymenu/remote_viewer"))
import viewer  # noqa: E402

PORT = 7787


class Sim:
    """One run of the sim, with a viewer connection that only gets frames when asked."""

    def __init__(self, sd_dir, log_path, extra_args=()):
        self.log_path = Path(log_path)
        self.log_file = open(self.log_path, "wb")
        self.proc = subprocess.Popen(
            [str(EXE), "--sd", str(sd_dir), "--port", str(PORT), *extra_args],
            stdout=self.log_file, stderr=subprocess.STDOUT, cwd=str(CLOCKER),
        )
        deadline = time.time() + 60
        while "Welcome to" not in self.log():
            if self.proc.poll() is not None:
                raise AssertionError(f"sim exited during boot (code {self.proc.returncode}), see {self.log_path}")
            if time.time() > deadline:
                raise AssertionError(f"sim didn't finish booting, see {self.log_path}")
            time.sleep(0.2)
        self.transport = viewer.SocketTransport(f"socket://localhost:{PORT}")
        self.ser = viewer.ViewerStream(self.transport)
        self.caps = viewer.discover_capabilities(self.ser)
        self.key("X", 0.3)     # stop live frames

    def log(self):
        return self.log_path.read_text(errors="replace")

    def key(self, cmd, pause=0.15):
        viewer.send_cmd(self.ser, 1, cmd)
        time.sleep(pause)

    def console(self, line, pause=1.0):
        self.ser.write(line.encode() + b"\n")
        time.sleep(pause)

    def _discard_input(self):
        time.sleep(0.2)
        self.ser.buffer.clear()
        while self.transport.in_waiting:
            self.transport.read(65536)

    def page_title(self):
        self._discard_input()
        self.key("?", 0)
        return viewer.read_capabilities_block(self.ser, timeout=2.0).get("page_title")

    def frame(self):
        self._discard_input()
        self.key("e", 0)
        return viewer.read_frame_packet(self.ser, self.caps.get("pixel_format", "RGB565"))

    def close(self):
        try:
            self.transport.close()
        finally:
            self.proc.kill()
            self.proc.wait()
            self.log_file.close()


def check(condition, message):
    if not condition:
        raise AssertionError(message)
    print("ok  ", message)


def saved_files(sd):
    # Turing Machine pattern durations are the live (modulated) note length, not a setting,
    # so they can differ between two saves of the same state.
    def lines(path):
        return [line for line in path.read_text().splitlines() if "~TM Pattern" not in line or "~duration=" not in line]
    return {str(p.relative_to(sd)): lines(p) for p in sorted(sd.rglob("*.txt"))}


def main():
    check(EXE.exists(), f"{EXE.name} is built")
    work = Path(tempfile.mkdtemp(prefix="clocker_sim_smoke_"))
    sd = work / "sd"
    sd.mkdir()
    print("work folder:", work)

    # run 1: boot, frames, input, change state, save
    sim = Sim(sd, work / "run1.log")
    try:
        check(int(sim.caps.get("pages", 0)) > 50, f"viewer hello: {sim.caps.get('pages')} pages")
        frame = sim.frame()
        check(frame.shape[:2] == (320, 240), "frame is 240x320 (portrait, like the hardware)")
        check(frame.reshape(-1, frame.shape[2]).std(axis=0).max() > 0, "frame isn't blank")

        first = sim.page_title()
        sim.key("f")
        second = sim.page_title()
        check(second != first, f"knob right moves to the next page ({first} -> {second})")
        sim.key("d")
        check(sim.page_title() == first, "knob left moves back")

        sim.console("listbehaviours")
        check("PC MIDI" in sim.log(), "the PC MIDI behaviour is there")

        sim.console("tempo 133")
        sim.console("save proj 0")
        sim.console("save snapshot 0")
        check((sd / "project0/project.txt").exists(), "project saved")
        check("Conductor~bpm=133" in (sd / "project0/project.txt").read_text(), "tempo is in the saved project")
        check((sd / "project0/sequences/sequence0.txt").exists(), "snapshot saved")
    finally:
        sim.close()
    before = saved_files(sd)

    # run 2: restart on the same folder, load, save again: the files should match
    sim = Sim(sd, work / "run2.log")
    try:
        check("Loaded project settings" in sim.log(), "project loads at boot")
        sim.console("load snapshot 0", 2.0)
        sim.console("save proj 0")
        sim.console("save snapshot 0")
    finally:
        sim.close()
    after = saved_files(sd)
    check(before.keys() == after.keys(), f"same files saved after reload: {sorted(after)}")
    for name in before:
        check(before[name] == after[name], f"{name} is the same after save -> restart -> load -> save")

    shutil.rmtree(work, ignore_errors=True)
    print("all passed")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as error:
        print("FAIL", error)
        sys.exit(1)
