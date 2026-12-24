#!/usr/bin/env python3
"""Simulator and mock server talk over real HTTP, including failures. Checks: nothing lost, nothing twice."""

import json
import pathlib
import re
import subprocess
import sys
import tempfile

from sim_harness import Simulator

ROOT = pathlib.Path(__file__).resolve().parent.parent


def start_server(data, *arguments):
    server = subprocess.Popen(
        [sys.executable, str(ROOT / "tools/mock_server.py"), "--host", "127.0.0.1", "--port", "0", "--data", str(data)]
        + list(arguments),
        stdout=subprocess.PIPE,
        text=True,
    )
    for line in server.stdout:
        match = re.search(r"http://[^:]+:(\d+)(/\S+)\"", line)
        if match:
            return server, f"http://127.0.0.1:{match[1]}{match[2]}"
    raise SystemExit("FAILED: the mock server did not start")


def solve(sim):
    sim.keys(" ")
    sim.wait_for(r"^\[RUNNING\] 00:00:01")
    sim.keys("h")
    sim.wait_for(r"^\[FINISHED\]")


def stored(data):
    return [json.loads(line) for line in (data / "results.jsonl").read_text().splitlines()]


def main():
    program = sys.argv[1]
    with tempfile.TemporaryDirectory() as folder:
        root = pathlib.Path(folder)
        server, url = start_server(root / "server", "--lose-answers", "1")
        try:
            sim = Simulator(program, root / "sim", "--sync-url", url)
            sim.wait_for(r"^\[READY\]")
            solve(sim)
            sim.keys(" ")
            sim.wait_for(r"^\[READY\].*pending=1")
            # The answer to the first attempt gets lost. The retry comes after 10 seconds.
            sim.wait_for(r"pending=0", timeout=20)
            assert len(stored(root / "server")) == 1, "the resent result was stored twice"
            print("OK  lost answer: sent again, stored once")

            solve(sim)
            sim.keys(" ")
            sim.wait_for(r"pending=0")
            results = stored(root / "server")
            assert len({r["id"] for r in results}) == 2, "expected two different results"
            assert all(1000 <= r["duration_ms"] < 4000 and r["started_at"] and r["finished_at"] for r in results), results
            print("OK  second result accepted at the first attempt")
            sim.quit()

            sim = Simulator(program, root / "sim", "--sync-url", url, "--token", "wrong")
            sim.wait_for(r"^\[READY\].*pending=0")
            solve(sim)
            sim.keys(" ")
            sim.wait_for(r"^\[READY\].*pending=1")
            sim.quit()
            assert len(stored(root / "server")) == 2, "a result with a wrong token was stored"
            print("OK  wrong token: nothing stored, the result stays on the device")
        finally:
            server.kill()


if __name__ == "__main__":
    main()
