"""Desktop sim MIDI test: clock and CC out, notes through the matrix, clock in, settings saved.

Needs a loopback port pair, where what's sent to one port arrives on the other.
By default it uses Windows MIDI Services' "Default App Loopback (A)" for the sim and
"(B)" for this test.  Install the viewer requirements plus mido and python-rtmidi, then:

    python desktop/tools/sim_midi_test.py [--sim-port NAME] [--test-port NAME]

Uses a fresh temporary SD folder and port 7787, like sim_smoke_test.py.
"""
import argparse
import shutil
import sys
import tempfile
import time
from pathlib import Path

import mido

from sim_smoke_test import Sim, check, EXE

MIDI_CHANNEL_1 = 0  # mido counts channels from 0


def find_port(names, wanted):
    for name in names:
        if wanted.lower() in name.lower():
            return name
    raise AssertionError(f"no MIDI port matching '{wanted}' in {names}")


def drain(port):
    for _ in port.iter_pending():
        pass


def collect(port, seconds):
    time.sleep(seconds)
    return list(port.iter_pending())


def count(messages, kind):
    return sum(1 for message in messages if message.type == kind)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--sim-port", default="Default App Loopback (A)")
    parser.add_argument("--test-port", default="Default App Loopback (B)")
    args = parser.parse_args()

    check(EXE.exists(), f"{EXE.name} is built")
    test_in = mido.open_input(find_port(mido.get_input_names(), args.test_port))
    test_out = mido.open_output(find_port(mido.get_output_names(), args.test_port))
    sim_args = ["--midi-in", args.sim_port, "--midi-out", args.sim_port]

    work = Path(tempfile.mkdtemp(prefix="clocker_sim_midi_"))
    sd = work / "sd"
    sd.mkdir()
    print("work folder:", work)

    # run 1: clock out, CC out, then change settings and save them
    sim = Sim(sd, work / "run1.log", sim_args)
    try:
        check("MIDI out: " in sim.log(), "sim opened its MIDI ports")
        drain(test_in)
        clocks = count(collect(test_in, 2.0), "clock")
        check(80 <= clocks <= 110, f"clock out at 120 BPM: {clocks} clocks in 2 s (expect ~96)")

        sim.console("loadline project behaviours~PC MIDI~CC 1~cc=30")
        sim.console("loadline project behaviours~PC MIDI~CC 1~channel=5")
        drain(test_in)
        sim.console("loadline snapshot behaviours~PC MIDI~CC 1~current_value=64")
        ccs = [m for m in collect(test_in, 0.5) if m.type == "control_change"]
        check(any(m.control == 30 and m.channel == 4 and m.value == 64 for m in ccs), f"CC 1 sends CC 30 = 64 on channel 5: {ccs}")

        sim.console("loadline project behaviours~PC MIDI~clock_enabled=0")
        drain(test_in)
        check(count(collect(test_in, 1.0), "clock") == 0, "clock out can be turned off")

        sim.console("save proj 0")
        sim.console("save snapshot 0")
    finally:
        sim.close()

    # route PC In 1 to PC Out 1 for run 2 (the console can't change routing)
    with open(sd / "project0/project.txt", "a") as project_file:
        project_file.write("midi_matrix~pc_usb_1~targets=PC : Host : 1\n")

    # run 2: the settings came back; notes pass through; external clock is followed
    sim = Sim(sd, work / "run2.log", sim_args)
    try:
        drain(test_in)
        check(count(collect(test_in, 1.0), "clock") == 0, "clock out stays off after restart")
        project = (sd / "project0/project.txt").read_text()
        check("behaviours~PC MIDI~CC 1~cc=30" in project, "CC 1's CC number is saved")

        drain(test_in)
        test_out.send(mido.Message("note_on", note=60, velocity=100, channel=MIDI_CHANNEL_1))
        time.sleep(0.3)
        test_out.send(mido.Message("note_off", note=60, velocity=0, channel=MIDI_CHANNEL_1))
        notes = [m for m in collect(test_in, 0.5) if m.type in ("note_on", "note_off")]
        check(any(m.type == "note_on" and m.note == 60 for m in notes), f"a note from PC In comes out of PC Out: {notes}")

        sim.console("loadline project behaviours~PC MIDI~clock_enabled=1")
        drain(test_in)
        test_out.send(mido.Message("start"))
        sent = 0
        started = time.time()
        while time.time() - started < 3.0:      # 100 BPM: 40 clocks a second
            test_out.send(mido.Message("clock"))
            sent += 1
            time.sleep(0.025)
        time.sleep(0.2)
        echoed = count(list(test_in.iter_pending()), "clock")
        check("pc_usb_midi_handle_start() called" in sim.log(), "Start from the PC is received")
        check(abs(echoed - sent) <= sent * 0.1, f"clock out follows external clock in: sent {sent}, got {echoed}")
    finally:
        sim.close()
        test_in.close()
        test_out.close()

    shutil.rmtree(work, ignore_errors=True)
    print("all passed")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as error:
        print("FAIL", error)
        sys.exit(1)
