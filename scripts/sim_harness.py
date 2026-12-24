"""Controls the simulator from a script. Without a terminal it prints one line per screen change."""

import queue
import re
import subprocess
import threading
import time


class Simulator:
    def __init__(self, program, data, *arguments):
        self.process = subprocess.Popen(
            [program, "--data", str(data), *arguments], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True
        )
        self._lines = queue.Queue()
        self.log = []
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        for line in self.process.stdout:
            self._lines.put(line.strip())

    def keys(self, keys):
        self.process.stdin.write(keys)
        self.process.stdin.flush()

    def wait_for(self, pattern, timeout=10):
        """Returns the match of the next screen that fits the pattern."""
        deadline = time.monotonic() + timeout
        while True:
            try:
                line = self._lines.get(timeout=max(0.01, deadline - time.monotonic()))
            except queue.Empty:
                self.kill()
                raise SystemExit(f"FAILED: no screen matched {pattern!r}. Last screens:\n  " + "\n  ".join(self.log[-8:]))
            self.log.append(line)
            match = re.search(pattern, line)
            if match:
                return match

    def kill(self):
        """Like cutting the power: the program gets no chance to save anything (SIGKILL)."""
        self.process.kill()
        self.process.wait()

    def quit(self):
        self.keys("q")
        self.process.wait(timeout=10)
