#!/usr/bin/env python3
"""A tiny stand-in for the MySpeedPuzzling server. Implements docs/SYNC-PROTOCOL.md.

Python standard library only. For testing in your own network: do not expose it to the internet.

  make mock-server                          normal operation
  make mock-server ARGS="--lose-answers 2"  store the first 2 requests, but "lose" the answers
  make mock-server ARGS="--fail 3"          answer the first 3 requests with an error
"""

import argparse
import datetime
import hmac
import json
import pathlib
import re
import socket
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import Lock

PATH = "/api/stopwatch/v1/results"
MAX_BODY = 1_000_000
MAX_RESULTS = 10
UUID_V4 = re.compile(r"^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$")
RFC3339_UTC = re.compile(r"^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z$")


def is_count(value):
    return isinstance(value, int) and not isinstance(value, bool) and value >= 0


def is_time(value):
    return value is None or (isinstance(value, str) and RFC3339_UTC.match(value) is not None)


def problem_with(result):
    """Returns why a result violates the contract, or None if it is fine."""
    if not isinstance(result, dict):
        return "not an object"
    if not isinstance(result.get("id"), str) or not UUID_V4.match(result["id"]):
        return "id is not a UUID v4"
    if not is_count(result.get("duration_ms")):
        return "duration_ms is not a non-negative integer"
    for key in ("started_at", "finished_at"):
        if key not in result or not is_time(result[key]):
            return f"{key} is neither null nor an RFC 3339 UTC time"
    pauses = result.get("pauses")
    if not is_count(result.get("pause_count")) or not isinstance(pauses, list) or len(pauses) > result["pause_count"]:
        return "pause_count and pauses do not match"
    for pause in pauses:
        if not isinstance(pause, dict) or not is_count(pause.get("at_ms")) or "duration_ms" not in pause:
            return "invalid pause"
        if pause["duration_ms"] is not None and not is_count(pause["duration_ms"]):
            return "invalid pause duration"
    return None


def readable(duration_ms):
    seconds = duration_ms // 1000
    return f"{seconds // 3600:02}:{seconds // 60 % 60:02}:{seconds % 60:02}"


class Store:
    """Results in a JSON-lines file. The id check and the write are one step, like a UNIQUE constraint."""

    def __init__(self, file):
        self._file = file
        self._lock = Lock()
        self._ids = set()
        if file.exists():
            self._ids = {json.loads(line)["id"] for line in file.read_text().splitlines() if line}

    def __len__(self):
        return len(self._ids)

    def add(self, device, result):
        with self._lock:
            if result["id"] in self._ids:
                return False
            with self._file.open("a") as out:
                out.write(json.dumps({**result, "device": device}) + "\n")
            self._ids.add(result["id"])
            return True


class Handler(BaseHTTPRequestHandler):
    # Set by main().
    store = None
    token = ""
    fail = 0
    lose_answers = 0

    def do_POST(self):
        if self.path != PATH:
            return self._answer(404, {"error": f"unknown path, use {PATH}"})
        if not hmac.compare_digest(self.headers.get("Authorization", "").encode(), f"Bearer {self.token}".encode()):
            return self._answer(401, {"error": "wrong or missing token"})
        length = self.headers.get("Content-Length", "")
        if not length.isdigit() or int(length) > MAX_BODY:
            return self._answer(400, {"error": "bad Content-Length"})
        try:
            request = json.loads(self.rfile.read(int(length)))
            device, results = request["device"]["id"], request["results"]
            if request["protocol"] != 1 or not isinstance(device, str) or not isinstance(results, list):
                raise ValueError
            if len(results) > MAX_RESULTS:
                raise ValueError
        except (ValueError, KeyError, TypeError):
            return self._answer(400, {"error": "malformed request"})

        if Handler.fail > 0:
            Handler.fail -= 1
            return self._answer(503, {"error": "simulated failure (--fail)"})

        answer = {"accepted": [], "duplicates": [], "rejected": []}
        for result in results:
            reason = problem_with(result)
            if reason:
                identifier = result.get("id") if isinstance(result, dict) else None
                answer["rejected"].append({"id": identifier, "reason": reason})
                self._say(f"  REJECTED   {identifier}: {reason}")
            elif self.store.add(device, result):
                answer["accepted"].append(result["id"])
                self._say(f"  stored     {readable(result['duration_ms'])}  pauses: {result['pause_count']}  "
                          f"finished: {result['finished_at'] or 'unknown'}  id: {result['id']}")
            else:
                answer["duplicates"].append(result["id"])
                self._say(f"  duplicate  {readable(result['duration_ms'])}  id: {result['id']} (not stored again)")

        if Handler.lose_answers > 0:
            Handler.lose_answers -= 1
            self._say("  answer LOST on purpose (--lose-answers): the stopwatch must send this again")
            self.close_connection = True
            return self.connection.shutdown(socket.SHUT_RDWR)
        return self._answer(200, answer)

    def do_GET(self):
        self._answer(200, {"message": "The mock server is running.", "stored_results": len(self.store)})

    def _answer(self, status, content):
        body = json.dumps(content).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _say(self, text):
        print(text, flush=True)

    def log_message(self, format, *args):
        self._say(f"{datetime.datetime.now():%H:%M:%S} {self.client_address[0]} {format % args}")


def lan_address():
    """The address of this computer in the local network. Sends nothing: UDP connect only picks a route."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        try:
            probe.connect(("192.0.2.1", 9))
            return probe.getsockname()[0]
        except OSError:
            return "127.0.0.1"


def main():
    parser = argparse.ArgumentParser(description="Mock sync server for the MySpeedPuzzling stopwatch")
    parser.add_argument("--host", default="0.0.0.0", help="address to listen on (default: all)")
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--token", default="dev-token")
    parser.add_argument("--data", type=pathlib.Path, default=pathlib.Path("mock-data"))
    parser.add_argument("--fail", type=int, default=0, metavar="N", help="answer the first N requests with 503")
    parser.add_argument("--lose-answers", type=int, default=0, metavar="N", help="store, but do not answer, N times")
    options = parser.parse_args()

    options.data.mkdir(parents=True, exist_ok=True)
    file = options.data / "results.jsonl"
    Handler.store = Store(file)
    Handler.token = options.token
    Handler.fail = options.fail
    Handler.lose_answers = options.lose_answers
    try:
        server = ThreadingHTTPServer((options.host, options.port), Handler)
    except OSError as error:
        raise SystemExit(f"Cannot listen on port {options.port}: {error.strerror}.\n"
                         f"Is another server running? Try: make mock-server ARGS=\"--port 8090\"")

    port = server.server_address[1]
    print("Mock sync server is running. Quit with Ctrl+C.\n")
    print("Put these two lines into include/secrets.h (the stopwatch must be in the same network):\n")
    print(f'  #define MSP_SYNC_URL "http://{lan_address()}:{port}{PATH}"')
    print(f'  #define MSP_API_TOKEN "{options.token}"\n')
    print(f"Results are stored in {file} ({len(Handler.store)} so far).\n", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopped.")


if __name__ == "__main__":
    main()
