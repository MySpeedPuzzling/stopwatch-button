# Hardware

What the prototype is made of, how it is wired, and what we do not know yet. The code follows this file: the pin
numbers live in [`src/platform/Pins.h`](src/platform/Pins.h).

> **Safety, before anything else**
>
> - **Unplug USB and switch the board OFF before you touch any wire.**
> - **Check the battery polarity before inserting the cell.** A reversed Li-ion cell can destroy the board and get
>   dangerously hot. See [Battery](#battery).
> - Never leave a charging Li-ion cell unattended while this is a prototype.

## Unverified assumptions

Nobody has powered this device up yet. Tick these off with the hardware test firmware (`make flash-hwtest`, see
[docs/FIRST-FLASH.md](docs/FIRST-FLASH.md)), and write down what you found.

- [ ] **Big button: NO or NC contact?** Probably NC (normally closed). The code works with both.
      *Test step 5 prints the idle level: `LOW` = NC, `HIGH` = NO.* Found: ______
- [ ] **Microswitch modules (▲ ▼): pin labels and polarity.** Is `OUT` really the output, and is it HIGH or LOW when
      idle? The code works with both polarities, but not with swapped VCC/GND/OUT wires. *Test step 5.* Found: ______
- [ ] **Display controller variant.** Does the picture look right with `SSD1309 NONAME0`, or is `NONAME2` needed?
      *Test step 3.* Found: ______
- [ ] **Green LED on GPIO3.** The schematic suggests one. Nothing depends on it. *Test step 8.* Found: ______
- [ ] **LED ring at 3.3 V.** Do all 16 LEDs light up in the right colours, without flicker? WS2812B LEDs are specified
      for a higher supply voltage, so this needs to be seen. *Test step 4.* Found: ______
- [ ] **Battery holder polarity.** Which end is `+`? Check the marking on the board, and confirm it with a multimeter.
      Found: ______
- [ ] **Does the 16340 cell physically fit the holder?** Protected cells are a little longer than unprotected ones.
      Found: ______

## Parts

| Part | Details |
|---|---|
| Board | **LilyGO T-OI Plus**: ESP32-C3 (RISC-V, single core, Wi-Fi + BLE), 4 MB flash |
| Display | 2.42" white OLED, 128×64, SSD1309 controller, I2C address 0x3C |
| Big button | HBY5-01M/R, 60 mm, red |
| ▲ and ▼ | two green microswitch modules (VCC, GND, OUT) |
| LED ring | 16 × WS2812B |
| Battery | protected Li-ion 16340, 750 mAh. Alternative: 1800 mAh LiPo soldered to the holder contacts |

On the board itself:

- **CH340K** USB-UART bridge behind the USB-C connector. The board does *not* use the ESP32's native USB. The serial
  console is UART0 (GPIO20/21), and the CH340K resets the chip into the bootloader through DTR/RTS.
- **TP4054** Li-ion charger, 500 mA.
- **ME6211** 3.3 V regulator (LDO). It feeds everything, including the display and the ring.
- ON/OFF slide switch, 16340 battery holder on the bottom, a Grove connector (unused).
- LEDs: red = power, blue = charging. Software controls neither.

## Pin map

| Function | Board label | GPIO | Goes to | Notes |
|---|---|---|---|---|
| Display clock | 19 | GPIO19 | OLED `SCL` | |
| Display data | 18 | GPIO18 | OLED `SDA` | |
| Big button | 4 | GPIO4 | terminal A | terminal B → GND; internal pull-up |
| Up ▲ | 5 | GPIO5 | module `OUT` | module VCC → 3V3, GND → GND |
| Down ▼ | 6 | GPIO6 | module `OUT` | same as ▲ |
| LED ring | 7 | GPIO7 | ring `DI` | ring powered from **3V3**, not 5V |
| Battery voltage | (internal) | GPIO2 | 100k/100k divider | battery voltage = ADC millivolts × 2. Strapping pin: input only |
| Possible green LED | (internal) | GPIO3 | – | unverified |
| Spare | 10 | GPIO10 | – | free, for example for a buzzer |
| **Do not use** | 5V, 8, 9, RST, TXD, RXD | – | – | 8 and 9 are strapping pins (9 = boot mode); TXD/RXD (GPIO21/20) go to the CH340K |

## Wiring summary

```
T-OI Plus                       Parts
---------                       -----
3V3 ──┬──────────────────────── OLED VCC
      ├──────────────────────── LED ring power (+)
      ├──────────────────────── ▲ module VCC
      └──────────────────────── ▼ module VCC
GND ──┬──────────────────────── OLED GND
      ├──────────────────────── LED ring GND
      ├──────────────────────── ▲ module GND
      ├──────────────────────── ▼ module GND
      └──────────────────────── big button, terminal B
19  ─────────────────────────── OLED SCL
18  ─────────────────────────── OLED SDA
4   ─────────────────────────── big button, terminal A
5   ─────────────────────────── ▲ module OUT
6   ─────────────────────────── ▼ module OUT
7   ─────────────────────────── LED ring DI
```

## Display

**The display does not answer on the I2C bus, and that is normal.** The module leaves its acknowledge (ACK) line
unconnected until the pads marked "D2" on its back are bridged. **Do not bridge them yet.**

Consequences:

- An I2C scanner will probably **not find** the display. It works anyway.
- The firmware uses U8g2's *software* I2C, which does not check for the ACK.
- The device cannot detect a missing or broken display. Only your eyes can.

If the picture is garbage or shifted, try the other controller variant. In [`platformio.ini`](platformio.ini) change
`-DMSP_OLED_VARIANT=0` to `-DMSP_OLED_VARIANT=2`, then flash again. The constructors are:

| `MSP_OLED_VARIANT` | U8g2 constructor |
|---|---|
| `0` (default) | `U8G2_SSD1309_128X64_NONAME0_F_SW_I2C(U8G2_R0, 19, 18, U8X8_PIN_NONE)` |
| `2` | `U8G2_SSD1309_128X64_NONAME2_F_SW_I2C(U8G2_R0, 19, 18, U8X8_PIN_NONE)` |

Later, once D2 is bridged, `-DMSP_OLED_HW_I2C=1` switches to hardware I2C, which is much faster. Without the bridge
that setting gives a blank display.

GPIO18 and GPIO19 are also the ESP32-C3's native USB pins. That is fine here: the board's USB connector goes to the
CH340K, and the firmware switches the pins to normal GPIO when it starts the display.

## Buttons

The firmware measures the level of each button during the first 200 ms after power-on and treats the *opposite* level
as "pressed". That is why it does not matter whether a contact is NO or NC, or which polarity a module has.

**Never hold a button while switching the device on.** The firmware would learn the pressed level as idle, and the
button would work inverted until the next restart. The fix is simple: let go, then switch OFF and ON.

## Power

- The 3.3 V regulator feeds the ESP32 (with short, high Wi-Fi current peaks), the display and the ring together.
- **Ring brightness is limited to 25 of 255 (about 10 %) in code**, in one place: `kLedChannelCap` in
  [`LedPatterns.h`](lib/msp_core/src/msp/LedPatterns.h). Do not raise it. The likely result would be random restarts
  ("brownout") when Wi-Fi starts.
- Every WS2812B draws about 1 mA even when dark, so the ring costs about 16 mA all the time. This matters for the
  battery life; see [docs/ROADMAP.md](docs/ROADMAP.md).
- Wi-Fi is off while the stopwatch is running and is only switched on to sync.

## Battery

- **Check polarity first.** Find the `+` marking of the holder and compare it with the cell. If you are not sure,
  measure it. Nothing on the board protects it against a reversed cell, as far as we know.
- The board has **no over-discharge protection**. Use only cells with their own protection circuit.
- The percentage is estimated from the voltage (4.20 V = 100 %, 3.30 V = 0 %) and smoothed. Expect roughly ±10 %.
- "Charging" is a guess from a rising voltage. The charger's state is not connected to the ESP32. Trust the blue LED.
- Below 3.35 V for 15 seconds, the firmware saves everything, shows "BATTERY EMPTY" and goes to deep sleep. Charge the
  device, then switch it OFF and ON.
- Without a battery, on USB only, the measured voltage is meaningless. The firmware then shows `--%` or a random value.

## Not part of this prototype

An ESP32-C6 DevKit (`esp32-c6-devkitc-1` class) is available. It will later become the USB radio gateway for the
competition version, see [docs/ROADMAP.md](docs/ROADMAP.md).
