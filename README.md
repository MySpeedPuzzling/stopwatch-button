# MySpeedPuzzling stopwatch

Firmware for a physical stopwatch with a big red button, made for speed puzzlers. Hit the button, solve the puzzle, hit
it again. Results are stored on the device and later synced to [MySpeedPuzzling](https://myspeedpuzzling.com).

Status: **v0.1, a prototype for home use.** Built and tested on a computer, not yet run on the real device.

## Just got the device? Start here

**[docs/FIRST-FLASH.md](docs/FIRST-FLASH.md)** walks you through everything, from installing the tools to the first
timed puzzle. No experience with microcontrollers needed.

## 60-second quick start (no device needed)

```sh
make setup   # installs PlatformIO and clang-format with Homebrew
make test    # runs the unit tests
make sim     # runs the stopwatch in your terminal
```

`make help` lists all commands.

## Documentation

| Document | What is in it |
|---|---|
| [docs/FIRST-FLASH.md](docs/FIRST-FLASH.md) | Step by step: flash the device, test the hardware, troubleshooting |
| [HARDWARE.md](HARDWARE.md) | Parts, wiring, pins, and what still needs to be verified |
| [docs/TESTING.md](docs/TESTING.md) | Unit tests, simulator, mock server, CI |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | How the code is organised, storage format, recovery |
| [docs/SYNC-PROTOCOL.md](docs/SYNC-PROTOCOL.md) | The JSON contract between the stopwatch and MySpeedPuzzling |
| [docs/ROADMAP.md](docs/ROADMAP.md) | What comes next |
| [CHANGELOG.md](CHANGELOG.md) | What changed |

## Repository map

```
lib/msp_core/      The stopwatch itself: pure C++17, no hardware. Start with src/msp/App.h
lib/msp_display/   Draws a screen into a U8g2 frame buffer (device, simulator and tests)
lib/msp_posix/     Stores files (LittleFS on the device, a folder on your computer)
src/app/           The stopwatch firmware (`make flash`)
src/hwtest/        The hardware test firmware (`make flash-hwtest`)
src/platform/      Drivers: display, LED ring, buttons, battery, Wi-Fi
src/sim/           The simulator (`make sim`)
test/              Unit tests (`make test`)
tools/             The mock sync server
scripts/           Helpers used by the Makefile and the build
platformio.ini     Build configuration, with all versions pinned
```
