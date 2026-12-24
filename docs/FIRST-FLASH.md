# First flash: from a soldered board to a working stopwatch

This guide assumes that you have never programmed a microcontroller. Follow it from top to bottom. Every step says what
you should see. If you see something else, go to [Troubleshooting](#troubleshooting).

"Flashing" means copying a program (the *firmware*) into the board's permanent memory. You can do it as often as you
like, and a wrong firmware cannot destroy the board. Wrong wiring can, so please read this first:

> **Safety**
>
> - **Unplug USB and switch the board OFF before you change any wiring.**
> - **Do the first flash on USB only, without a battery.** Insert the battery later, in [step 8](#8-the-battery).
> - A Li-ion cell inserted the wrong way round can destroy the board and get dangerously hot.
> - If anything smells, smokes or gets too hot to touch: unplug USB, remove the battery.

**Contents:** [1 Tools](#1-install-the-tools) · [2 Build](#2-build-everything-once) ·
[3 Plug in](#3-plug-in-the-board) · [4 Flash the test](#4-flash-the-hardware-test) ·
[5 Run the test](#5-go-through-the-hardware-test) · [6 Flash the stopwatch](#6-flash-the-stopwatch) ·
[7 Wi-Fi and sync](#7-wi-fi-and-sync-optional) · [8 Battery](#8-the-battery) ·
[Troubleshooting](#troubleshooting) · [What to send when it does not work](#what-to-send-when-it-does-not-work)

---

## 1. Install the tools

Open the Terminal and go to the project folder. All commands in this guide are meant to be run there.

```sh
cd ~/www/myspeedpuzzling/stopwatch-button
make setup
```

This checks for, and if necessary installs, two tools with Homebrew:

- **PlatformIO** downloads the compiler for the ESP32 chip, builds the firmware and copies it to the board.
- **clang-format** formats the source code. You only need it to change the code.

You should see `Done. Next step: make test` at the end.

*Optional:* open the folder in VS Code and accept the recommended extension "PlatformIO IDE". You do not need it for
this guide.

## 2. Build everything once

Do this before you touch the board. If this works, the computer side is fine.

```sh
make test
make build
```

- `make test` ends with a line like `125 test cases: 125 succeeded`. The number may differ, `failed` must not appear.
- `make build` ends with `[SUCCESS]`. The first build downloads the compiler (about 5 GB of disk space) and can take
  many minutes. After that, builds take seconds.

You can also try the stopwatch in the Terminal now: `make sim`. Space is the big button, `h` holds it, `q` quits.

## 3. Plug in the board

1. No battery in the holder. Look over the wiring once more with the table in [HARDWARE.md](../HARDWARE.md#pin-map).
2. **Switch the board ON** with the small slide switch.
3. Connect it to the Mac with a **USB-C data cable**. Many cables can only charge, and you cannot tell by looking. Use
   one that has transferred files or synced a phone before.
4. **Do not touch any button** while the board starts.

You should see the **red LED** on the board. It means the board has power.

Now ask the Mac which port the board got:

```sh
make ports
```

You should see something like this (the number at the end will differ):

```
Serial ports on this computer:
  /dev/cu.Bluetooth-Incoming-Port   (part of macOS, ignore)
  /dev/cu.usbserial-110   <-- this looks like the board

'make flash' and 'make monitor' will use: /dev/cu.usbserial-110
```

macOS may ask whether you want to allow the accessory to connect. Click **Allow**.

No line with "this looks like the board"? → [The board is not found](#the-board-is-not-found)

## 4. Flash the hardware test

This is not the stopwatch yet. It is a small program that checks one part after the other.

```sh
make flash-hwtest
```

It builds first and then uploads. A successful upload looks roughly like this:

```
Configuring upload protocol...
Uploading .pio/build/hwtest/firmware.bin
esptool v5.4.0
Serial port /dev/cu.usbserial-110:
Connecting....
Connected to ESP32-C3 on /dev/cu.usbserial-110:
...
Writing at 0x00010000... (3 %)
...
Hash of data verified.
Hard resetting via RTS pin...
========================= [SUCCESS] Took 25.31 seconds =========================
```

The important parts are `Hash of data verified` and `[SUCCESS]`. The board then restarts by itself.

`Failed to connect` or a timeout? → [Failed to connect to ESP32-C3](#failed-to-connect-to-esp32-c3)

## 5. Go through the hardware test

Open the *serial monitor*. It shows what the board prints:

```sh
make monitor
```

Opening the monitor may restart the board. That is normal. **Press Enter** if you see nothing. You should see step 1:

```
===== STEP 1 of 8: Start =====
  Firmware      0.1.0 (abc1234)
  Chip          ESP32-C3, revision 4, 160 MHz
  Flash         4 MB (expected: 4)
  ...
  EXPECT:  chip ESP32-C3, 4 MB flash, and a welcome text on the display.
  IF NOT:  ...
  Press Enter for the next step.
```

Everything works from the keyboard, even if the display and all buttons are dead:

| Key | What it does |
|---|---|
| Enter or `n` | next step |
| `b` | one step back |
| `r` | repeat this step |
| `1` … `8` | go to that step |
| `v` | switch to the other display variant |
| `h` | help |
| Ctrl+C | close the monitor (the board keeps running) |

On the device, a press of the big button also means "next".

**What each step should show:**

| Step | You should see | If not |
|---|---|---|
| **1 Start** | Chip ESP32-C3, 4 MB flash. A welcome text on the display. | Text in the Terminal but a dark display: continue, step 3 examines it. |
| **2 I2C scan** | Most likely **"Nothing found". This is normal!** The display is built so that it does not answer. | Nothing can go wrong here. |
| **3 Display** | Four pictures in turn: a frame with a cross and a disc, all white, a chessboard, `12:34:56`. The frame touches all four edges. | [Display problems](#the-display-is-blank-or-shows-garbage) |
| **4 LED ring** | A white dot runs around the ring once. Then all LEDs red, green, blue. They are rather dim, on purpose. | [Ring problems](#the-ring-is-dark-or-has-wrong-colours) |
| **5 Buttons** | Press each button: its line shows `PRESSED` only while you hold it, and a part of the ring lights up. | [Button problems](#a-button-is-inverted-stuck-or-dead) |
| **6 Battery** | Without a battery any value is fine. With one: 3.3 to 4.2 V. | Compare it with a multimeter. |
| **7 Wi-Fi** | A list of networks, with yours among them if it is a 2.4 GHz network. | A restart here: [Brownout](#the-board-restarts-by-itself) |
| **8 GPIO3 LED** | *Perhaps* a blinking green LED on the board. | That is fine. We want to find out whether it exists. |

In step 5, hold the big button for 1.5 seconds to continue, because a short press is what you are testing.

**Write down what you found.** Open [HARDWARE.md](../HARDWARE.md#unverified-assumptions) and tick off the list. The
"idle level" lines from step 5 are especially useful.

If the display only looks right after pressing `v`: open `platformio.ini`, change `-DMSP_OLED_VARIANT=0` to
`-DMSP_OLED_VARIANT=2`, and save. The stopwatch then uses that variant too.

## 6. Flash the stopwatch

Close the monitor with **Ctrl+C** first, because only one program can use the port at a time. Then:

```sh
make flash
make monitor
```

On the very first start, the board shows "Starting..." for a few seconds while it prepares its storage. **The monitor may
show alarming red lines then. They are normal, once:**

```
E (3651) esp_littlefs: ... Corrupted dir pair at {0x0, 0x1}
E (3653) esp_littlefs: mount failed,  (-84)
[storage] first start: formatting the data partition, this takes a few seconds
...
[storage] OK, 8192 of 917504 bytes used
```

The last line counts: `[storage] OK`. If you opened the monitor too late to see all this, that is fine too. Then the
display shows:

![The start screen](images/ready.png)

In the top row: the state, the number of results not synced yet, the sync symbol, and the battery. Without a
`secrets.h` the sync symbol is a dash, and results simply stay on the device.

**Your first run:**

1. **Press** the big button. The time starts, the ring turns green, and a brighter LED moves around it once per minute.
2. **Press** again: paused, the ring is amber. **Press** again: it continues.
3. **Hold** the button for 1.5 seconds: finished and saved, the ring flashes blue. The time you held the button is not
   counted. The clock stopped when the button went down.
4. **Press** once more: back to the start screen, which now shows your last time.

![Running](images/running.png)

**Try the power-loss protection:** start the stopwatch, wait at least 35 seconds, and switch the board OFF. Switch it ON
again without touching a button. It shows the session as paused, with the time of the last automatic save (every 30
seconds):

![Recovered after a power loss](images/recovered.png)

**The menu:** on the start screen press ▲ or ▼. Then ▲▼ move, a press selects, and holding goes back.

![The menu](images/menu.png)

## 7. Wi-Fi and sync (optional)

The real MySpeedPuzzling server does not support the stopwatch yet. You can test against a small server on your Mac.

**1.** In a **second** Terminal window, in the project folder:

```sh
make mock-server
```

It prints two lines for the next step. If macOS asks whether Python may accept incoming connections, click **Allow**.
Leave the window open.

**2.** In the first window, create your personal configuration:

```sh
cp include/secrets.example.h include/secrets.h
open -t include/secrets.h
```

Fill in your Wi-Fi name and password, replace the `MSP_SYNC_URL` line with the one the mock server printed, and save.
Git ignores this file, so your password does not get published.

- The ESP32-C3 can only use **2.4 GHz** Wi-Fi.
- Upper and lower case matter in the Wi-Fi name.
- The Mac and the stopwatch must be in the same network. Guest networks often block connections between devices.

**3.** Flash again and watch:

```sh
make flash
make monitor
```

**4.** Time something short and finish it. In the monitor you should see:

```
[sync] connecting to Wi-Fi "your-wifi-name"
[sync] connected, address 192.168.1.42, signal -55 dBm
[sync] sent 1 result(s), HTTP 200, 1 acknowledged, 0 rejected
```

The mock server prints `stored 00:00:12 …`, and the number of unsynced results on the display disappears.

**5.** Now try to lose a result: stop the mock server with Ctrl+C and time something else. The display shows the result
as not synced, with a cross. Start the server again. Then either wait for the next attempt or choose *Wi-Fi / sync* in
the menu and press the big button. The result arrives.

The stopwatch never connects while it is running, only before a start and after a finish or during a pause.

## 8. The battery

Only when everything works on USB:

1. Unplug USB and switch the board **OFF**.
2. Find the **+** marking of the battery holder and compare it with the cell. If there is no clear marking, do not
   guess: measure it, or send a photo.
3. Insert the cell. If it does not fit without force, stop and write that down in HARDWARE.md.
4. Switch **ON**. The device should start without USB.
5. Plug in USB. The blue LED shows that the battery is charging. Stay nearby during the first charge.
6. Compare the voltage in the menu under *Battery* with a multimeter.

---

## Troubleshooting

### The board is not found

`make ports` shows no board, or `make flash` says "No board found".

1. **Try another USB-C cable.** This is the cause in most cases.
2. Is the switch ON? Is the red LED lit?
3. Plug it directly into the Mac, without a hub or adapter, and try another port.
4. Did macOS ask to allow the accessory? See *System Settings → Privacy & Security → Accessories*.
5. Unplug it, run `ls /dev/cu.*`, plug it in, and run it again. A new line is the board. If its name is unusual, use it
   directly: `make flash PORT=/dev/cu.the-new-name`.
6. Is there really nothing new? The USB chip on the board is a CH340K. macOS has had a driver for this family since
   version 11. If it still does not appear with a good cable, install the manufacturer's driver: search for "WCH CH34x
   macOS driver" and download it only from **wch.cn** or **wch-ic.com**. Restart the Mac. The port is then called
   `/dev/cu.wchusbserial…`.

### Port is busy

`Resource busy` or `could not open port`: another program uses the port. Close every other `make monitor`, and the
serial monitor in VS Code.

### Failed to connect to ESP32-C3

`Failed to connect to ESP32-C3`, `No serial data received`, or it hangs at `Connecting......`

The computer normally puts the chip into download mode by itself. If that does not work, first just try again, then
unplug and replug the board and try once more. If it still fails, do it by hand:

1. Leave the board connected to USB and switched ON.
2. Connect the pin labelled **9** (GPIO9) to **GND** with a jumper wire. Look twice: it must be 9 and GND, nothing else.
3. Restart the chip while the wire is connected: press and release the reset button, or switch the board OFF and ON.
4. Run `make flash-hwtest` (or `make flash`).
5. **Remove the wire**, then switch OFF and ON. With the wire in place, the program will not start.

### The upload starts and then fails

`The chip stopped responding`, `Invalid head of packet`, or it stops at some percentage: the connection is too fast for
this cable. In `platformio.ini` change `upload_speed = 460800` to `upload_speed = 115200` and try again.

### The monitor shows garbage or nothing

- **Garbage:** the speed must be 115200. `make monitor` sets it. In other programs set it yourself.
- **A few odd characters right after a restart** are harmless.
- **Nothing:** press Enter (hardware test). The stopwatch only prints when something happens, so press the big button, or
  switch OFF and ON.
- **The board does nothing as long as the monitor is open:** add these two lines to `platformio.ini` below
  `monitor_speed`, and try again:

  ```ini
  monitor_dtr = 0
  monitor_rts = 0
  ```

### The display is blank or shows garbage

Remember: "Nothing found" in the I2C scan is normal and does not mean that the display is broken.

- **Garbage, shifted, or wrapped around the edge:** press `v` in step 3 of the hardware test. If the other variant looks
  right, set `-DMSP_OLED_VARIANT=2` in `platformio.ini`.
- **Blank:** switch OFF, unplug, and check these four wires: display `SDA` → 18, `SCL` → 19, `VCC` → 3V3, `GND` → GND.
  Swapped SDA and SCL are the most common mistake. Press `v` as well.
- Check that `platformio.ini` says `-DMSP_OLED_HW_I2C=0`. The value `1` gives a blank display until D2 is bridged.

### The ring is dark or has wrong colours

- **Completely dark:** the data wire must go from 7 to **DI** (data in), not DO. Check 3V3 and GND of the ring.
- **Only the first LEDs work:** the first dark LED, or the solder joint before it, is the problem.
- **Flicker or random colours:** the ring runs at 3.3 V, which is below what these LEDs are specified for. Check for a
  short, solid GND connection. Write down what you see.
- **Red and green are swapped:** another LED type. Change `NEO_GRB` to `NEO_RGB` in `src/platform/LedRing.cpp`.
- **Dark in the stopwatch, but fine in the test:** *Settings → LED brightness* may be "off".

### A button is inverted, stuck or dead

- **Inverted** (pressed when you let go), or the stopwatch starts by itself: the button was touched while the board
  started. Let go of everything, and switch OFF and ON.
- **"UNSTABLE during start"** in step 5: a loose wire, or it was touched.
- **▲ or ▼ never reacts:** check that the wire is on the module's `OUT` pin, and check VCC and GND.
- **The big button never reacts:** one terminal goes to 4, the other to GND. If the switch has more than two terminals,
  you may have connected two that do not belong together. Try the other pair (switch OFF first).

### The board restarts by itself

If the hardware test shows `BROWNOUT` as the reason for the last restart (step 1), the voltage dropped for a moment.
Wi-Fi is the most demanding moment.

- Use a different cable, and plug it directly into the Mac.
- On battery: charge it.
- Unplug USB, disconnect the ring's 3V3 wire, and try step 7 again. If it works without the ring, write that down.

`CRASH` or `WATCHDOG`: a bug in the firmware. Please send the log.

### "STORAGE ERROR" on the display

The stopwatch runs, but cannot save. Switch OFF and ON. If it stays, `make erase` followed by `make flash` starts from
scratch. **This deletes all results that were not synced.**

### Start from zero

```sh
make erase
make flash-hwtest
```

`make erase` deletes everything on the board, including stored results, so it asks you to type `erase`.

## What to send when it does not work

Send these to Claude, and say which step of this guide you were at:

1. **The log.** Record it into a file, then go through the failing step again:

   ```sh
   make monitor | tee stopwatch-log.txt
   ```

   Press Ctrl+C when you are done and send `stopwatch-log.txt`. The log can contain the names of Wi-Fi networks nearby,
   but never your password.
2. **A photo of the display** and one of the wiring.
3. **What you expected and what you saw instead.**

## Flashing a build from GitHub

You do not need this normally. Every CI run stores the finished firmware, so you can flash exactly what was tested:

```sh
gh run download --name firmware-toi --dir ci-firmware
pio pkg exec -p tool-esptool -- esptool --chip esp32c3 --port /dev/cu.usbserial-110 write-flash \
  0x0 ci-firmware/bootloader.bin 0x8000 ci-firmware/partitions.bin 0x10000 ci-firmware/firmware.bin
```

Use your own port from `make ports`. CI builds contain no `secrets.h`, so they work offline only.
