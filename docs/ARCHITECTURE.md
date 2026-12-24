# Architecture

Ports and adapters. If you know Symfony: `msp_core` is the domain with its interfaces, `src/platform` is the
infrastructure, and `main.cpp` is the service container.

```
              buttons        battery                                  display      LED ring
                 │              │                                        ▲            ▲
   src/platform  │              │                                        │            │
 ────────────────▼──────────────▼────────────────────────────────────────┼────────────┼─────
   lib/msp_core  ButtonEvent    millivolts                          ScreenModel    LedFrame
                 │              │                                        │            │
                 └──────────►  App  ◄────────────────────────────────────┴────────────┘
                                │   Stopwatch · MenuModel · Settings · BatteryEstimator · LedPatterns
                                ├── Journal ─────────────► IStorage
                                ├── SyncScheduler ───────► ISyncTransport
                                └── IClock, IRandom
```

| Port (`lib/msp_core`) | Device | Simulator | Tests |
|---|---|---|---|
| `IClock` | `EspClock` | system clock | `FakeClock` |
| `IRandom` | `EspRandom` | system | `FakeRandom` |
| `IStorage` | `FileStorage` on LittleFS | `FileStorage` in `sim-data/` | `MemoryStorage`, and `FileStorage` |
| `ISyncTransport` | `WifiSyncTransport` | pretended, or HTTP | `FakeTransport` |

Rules:

- `lib/msp_core` includes no Arduino or ESP-IDF header, does no I/O and never reads a clock by itself. ArduinoJson is its
  only dependency, used in one file.
- Decisions belong to the core. A driver in `src/platform` should have nothing worth a unit test.
- `App` decides *what* is on the screen (`ScreenModel`), `lib/msp_display` *how* it is drawn. The latter uses only U8g2's
  C API, so the simulator and the tests draw the same pixels as the device.

## Main loop and time

`loop()` never waits. It collects button events, lets the `App` do its work, and draws at most about 16 times a second.
Three things could still disturb the timing, and each has its answer:

- **Drawing is slow**, because the display needs software I2C. Only changed 8×8 tiles are sent.
- **The loop can be late.** So a timer samples the buttons every 2 ms and records *when* they changed. The stopwatch
  calculates with that moment, not with the moment the loop got around to it.
- **The network blocks for seconds.** So it runs in its own FreeRTOS task, which only receives a copy of the results and
  returns an outcome. Only the main loop touches the journal.

Durations come from the monotonic `esp_timer`. The wall clock (NTP) is metadata: it may be missing, or jump, without
changing any result.

A press counts from when the button goes down. Pausing reacts at once. A long press then turns that pause into
"finished", so holding the button does not add 1.5 seconds. While paused, the device cannot know yet whether a press
means "resume" or "finish", so it decides on release, but counts from the press.

## Storage

There are two files on the LittleFS partition: `settings.cfg` and `journal.log`.

The journal is an append-only event log with one line per event: a payload and its CRC-32.

```
S 7d3f1c5e-6b0a-4c1e-9a52-0f5f2f6f9b11 1798135200000*5b1c09aa
C 30000 1798135230000*0c7be1f2
P 41200 1798135241200*...
```

(The checksums here are only examples.)

| Record | Fields | Meaning |
|---|---|---|
| `S` | id, wall time | Session started |
| `C` | elapsed, wall time | Checkpoint, every 30 s while running |
| `P` | elapsed, wall time | Paused |
| `R` | elapsed, wall time, pause length | Resumed |
| `F` | id, duration, start, end, pauses | Finished. Complete in itself: this *is* the outbox entry |
| `A` | id | The server has confirmed the result |
| `O` | id, start, elapsed, running, wall time, pauses | Open session, written by compaction only |

Times are in milliseconds, `-` means unknown.

**There is no separate outbox file.** The outbox is "every `F` without an `A`". With two files, a power loss between two
writes could finish a session without queueing the result. With one line, that cannot happen.

**Power loss.** Every event is synced to flash before the code continues. A half-written last line fails its checksum
and is skipped, and the next event starts on a new line. LittleFS itself is designed to survive power loss as well.

**Failed writes** stay in RAM and are retried every 5 seconds, while the display shows `! STORAGE ERROR`. If the log
cannot be read at boot, the device still appends to it, but never compacts, because that would erase what it could not
read. The data partition is formatted automatically only if this device has never used it before.

**Compaction** writes the current state to a new file and renames it over the old one, which is atomic. It starts at 32
KB when no session is running, and at 128 KB (about a day and a half of checkpoints) during one. The history keeps the
last 50 synced results. Unsynced results are never dropped.

**Flash wear.** A running stopwatch writes 120 checkpoints per hour, about 4 KB of data. LittleFS spreads writes over the
896 KB partition (224 blocks of 4 KB, each typically good for 100,000 erase cycles). Even if every checkpoint erased a
whole block, this would last more than 180,000 hours of running time.

## Recovery

At boot, the journal is replayed. If a session is open, it is restored as **paused** with the last known time, and the
display says `RECOVERED`. It does not simply continue, because the device cannot know how long it was off. At most the
last 30 seconds are lost. Pausing and finishing are saved at once.

The device cannot distinguish a power failure from somebody switching it off during a pause, so the message is the same.

## Sync

`SyncScheduler` decides when: after a finish, on request, after a failure with growing delays, but never while the
stopwatch runs. `SyncProtocol` builds and parses the JSON. `WifiSyncTransport` carries it. The contract is described in
[SYNC-PROTOCOL.md](SYNC-PROTOCOL.md).

## Later: radio and competitions

The competition version (100 to 1000 devices, ESP-NOW or 802.15.4, an ESP32-C6 as a USB gateway) is out of scope for
v0.1, but this is where it plugs in:

- **Transport:** implement `ISyncTransport` as `RadioSyncTransport` and pass it to `App` in `main.cpp`. The interface only
  says "deliver this batch in the background and tell me which ids arrived", which suits a radio link. Radio packets are
  small, so expect a compact binary encoding next to `SyncProtocol`, with the gateway translating to JSON.
- **Idempotency** is already there. Radio loses packets and acknowledgements, and the id-based outbox does not mind.
- **Live events:** a competition wants to know about a start or a stop at once. `App` already has one method for each
  (`startSession`, `pauseSession`, …), where an `IEventSink` port could be called.
- **Another display:** a segment LCD needs a new renderer for `ScreenModel`. The core stays the same.
