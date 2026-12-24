# Roadmap

Not promises, and not in a fixed order after the first point.

## Next: verify the prototype

- Go through [FIRST-FLASH.md](FIRST-FLASH.md) and tick off the unverified assumptions in
  [HARDWARE.md](../HARDWARE.md#unverified-assumptions).
- Measure the current: idle, running, during Wi-Fi.
- Bridge "D2" on the display and switch to hardware I2C (`-DMSP_OLED_HW_I2C=1`).

## Home version

- **Wi-Fi setup without a computer.** Like a washing machine: the device opens its own network, the phone shows a page
  where you choose your Wi-Fi. Replaces `secrets.h`.
- **Pairing with an MSP account.** The device shows a code, you enter it on the website, and the device receives its own
  token, which can be revoked.
- **The endpoint in MSP**, see [SYNC-PROTOCOL.md](SYNC-PROTOCOL.md), and an inbox where the user assigns the puzzle.
- **Battery life.** Target: more than 50 hours on the product battery. The firmware does not save power yet. Ideas: light
  sleep between seconds, dimming or switching off the display, deep sleep when idle. The LED ring draws about 16 mA even
  when dark, so it needs a switch transistor.
- **OTA updates** over Wi-Fi. The flash layout already has two app slots for this.
- **Enclosure.**

## Competition version

- 100 to 1000 devices in one room, controlled and read centrally.
- Radio: ESP-NOW or 802.15.4 instead of Wi-Fi.
- Gateway: an ESP32-C6 DevKit (`esp32-c6-devkitc-1` class) connects the radio to a laptop over USB.
- Segment LCD: readable in bright light, and needs very little power.

How this fits into the code: [ARCHITECTURE.md](ARCHITECTURE.md#later-radio-and-competitions).
