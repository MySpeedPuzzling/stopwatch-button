#!/usr/bin/env python3
"""Runs the real simulator, kills it in the middle of a session and checks what survives."""

import sys
import tempfile

from sim_harness import Simulator


def main():
    program = sys.argv[1]
    with tempfile.TemporaryDirectory() as data:
        sim = Simulator(program, data)
        sim.wait_for(r"^\[READY\]")
        sim.keys(" ")
        sim.wait_for(r"^\[RUNNING\] 00:00:02")
        sim.keys(" ")
        sim.wait_for(r"^\[PAUSED\] 00:00:0[23]")
        sim.keys(" ")
        sim.wait_for(r"^\[RUNNING\] 00:00:04")
        sim.kill()
        print("OK  killed in the middle of a session")

        # Too short for a 30 s checkpoint: the last saved value is the one from the resume.
        sim = Simulator(program, data)
        sim.wait_for(r"^\[RECOVERED\] 00:00:0[23].*Power was lost")
        print("OK  restarted: session recovered as paused")
        sim.keys("h")
        sim.wait_for(r"^\[FINISHED\] 00:00:0[23]")
        sim.kill()

        sim = Simulator(program, data)
        sim.wait_for(r"^\[READY\].*Last 00:00:0[23]")
        print("OK  killed right after finishing: the result is still there")
        sim.wait_for(r"pending=0")
        print("OK  and it was synced after the restart")
        sim.quit()


if __name__ == "__main__":
    main()
