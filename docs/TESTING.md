# Testing

Everything except the drivers in `src/platform` is tested on the computer, without a device.

| Command | What it does | Time |
|---|---|---|
| `make test` | Unit tests of the core, the storage and the display | seconds |
| `make sim` | The stopwatch in your terminal | – |
| `make sim-test` | Starts the simulator, kills it in the middle of a session, checks what survived | seconds |
| `make mock-test` | Simulator and mock server over real HTTP, including a lost answer and a wrong token | about 20 s |
| `make check` | Everything that CI runs, including both firmware builds | a minute or two |

`make -j4 check` runs the independent parts side by side.

## Unit tests

They live in `test/test_*`, one folder per topic, and use the [Unity](https://github.com/ThrowTheSwitch/Unity) framework.
To run a single folder:

```sh
pio test -e native -f test_journal
```

| Folder | What it covers |
|---|---|
| `test_time_format` | 0 s, 59:59, 24 h, 99:59:59, more than 100 h, tenths, dates |
| `test_stopwatch` | All transitions including the illegal ones, pauses, countdown |
| `test_buttons` | Bouncing, long press, repeat, both polarities, late delivery |
| `test_menu` | Navigation and scrolling |
| `test_battery` | Curve, clamping, smoothing, no battery, critical voltage |
| `test_leds` | **No frame of any pattern exceeds the brightness cap** |
| `test_journal` | Replay, compaction, failing flash, and a **power cut after every single byte** of a session |
| `test_storage` | The real file storage in a temporary folder |
| `test_sync` | Backoff, lost answers, duplicates, rejected results |
| `test_protocol` | The JSON is exactly the example in [SYNC-PROTOCOL.md](SYNC-PROTOCOL.md) |
| `test_app` | The complete application, driven by raw button levels |
| `test_display` | The real fonts in a real frame buffer: everything fits, nothing overlaps |

The fakes (clock, storage that fails on demand, transport) are in `test/support/Fakes.h`.

## Simulator

```sh
make sim
```

| Key | Meaning |
|---|---|
| space | press the big button |
| `h` | hold the big button (long press) |
| `w` / `s` or arrow keys | ▲ / ▼ |
| `v` | show the real pixels of the display (needs a terminal at least 130 columns wide) |
| `n` | switch the pretended network on and off |
| `b` | empty the battery (the shutdown follows after about half a minute) |
| `q` | quit |

It runs the same application core, the same storage code and the same drawing code as the device. Its data is in
`sim-data/`, in readable text files.

**Try a power loss:** start a session, wait 35 seconds, then run `pkill -9 -f build/sim/program` in another terminal.
Start `make sim` again: the session is back, paused, at the last checkpoint. If your terminal behaves strangely after
the kill, type `reset`.

**Sync with the mock server** instead of the pretended one:

```sh
make mock-server
make sim ARGS="--sync-url http://localhost:8080/api/stopwatch/v1/results"   # in a second terminal
```

`make screenshots` redraws the pictures in `docs/images`.

## Mock server

`make mock-server` implements [SYNC-PROTOCOL.md](SYNC-PROTOCOL.md) and validates every request strictly. Results go to
`mock-data/results.jsonl`. Useful options:

```sh
make mock-server ARGS="--fail 3"           # answers the first 3 requests with an error
make mock-server ARGS="--lose-answers 1"   # stores the first request but does not answer
make mock-server ARGS="--port 8090 --token my-token"
```

## CI

`.github/workflows/ci.yml` runs for every push and pull request:

1. formatting check, unit tests, both end-to-end tests,
2. builds of `toi` and `hwtest`, each stored for download as `firmware-toi` and `firmware-hwtest`.

## What the tests cannot tell

They say nothing about the wiring, voltages, the real display controller, real contact bounce, the radio, the battery
life, or whether the drivers in `src/platform` work. That is what the hardware test firmware is for:
[FIRST-FLASH.md](FIRST-FLASH.md).
