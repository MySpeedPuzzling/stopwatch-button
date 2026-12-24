# Changelog

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [0.1.0] - 2026-12-24

First version. Tested on a computer, **not yet on the real device**.

### Added

- Stopwatch with start, pause, resume and finish on one button, optional 3-2-1 countdown and tenths of a second,
  sessions of up to 999 hours on the display.
- Every event is saved at once. An interrupted session is restored as paused after a power loss.
- Menu: history, battery, sync status, settings, hardware test, about.
- LED ring patterns with a hard brightness limit of 10 %.
- Battery estimate, and a safe shutdown when the battery is empty.
- Offline-first sync over Wi-Fi with an outbox, retries and duplicate protection. Protocol version 1.
- Hardware test firmware (`hwtest`), controlled by the button or the keyboard.
- Simulator, mock sync server, unit and end-to-end tests, CI.
