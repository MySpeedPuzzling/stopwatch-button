#!/bin/sh
# Prints the serial port of the board, or explains what to do when there is none.
#   find-port.sh            find it automatically
#   find-port.sh <port>     use exactly this port
#   find-port.sh --explain  human-readable list
set -u

# The CH340K shows up as usbserial-* with Apple's driver and wchusbserial* with the driver from WCH.
# With both drivers installed the same board appears twice, so prefer the WCH name and take one.
candidates() {
    ls /dev/cu.wchusbserial* /dev/cu.usbserial* /dev/ttyUSB* /dev/ttyCH341USB* 2>/dev/null
}

no_board() {
    cat >&2 <<'TEXT'
No board found.

Check, in this order:
  1. Is the USB-C cable a DATA cable? Many cables only charge. This is the most common problem.
  2. Is the board switched ON (the small slide switch)? The red LED must be lit.
  3. Is it plugged directly into the Mac, not through a hub?

Then run: make ports
More help: docs/FIRST-FLASH.md, section "Troubleshooting".
TEXT
}

found=$(candidates)
count=$(printf '%s' "$found" | grep -c . || true)

if [ "${1:-}" = "--explain" ]; then
    echo "Serial ports on this computer:"
    for port in /dev/cu.* /dev/ttyUSB* /dev/ttyACM*; do
        [ -e "$port" ] || continue
        case "$port" in
            *usbserial* | *wchusbserial* | *ttyUSB* | *ttyCH341USB*) echo "  $port   <-- this looks like the board" ;;
            *Bluetooth* | *debug-console*) echo "  $port   (part of macOS, ignore)" ;;
            *) echo "  $port   (something else)" ;;
        esac
    done
    echo
    if [ "$count" -eq 0 ]; then
        no_board
    else
        echo "'make flash' and 'make monitor' will use: $(printf '%s\n' "$found" | head -n 1)"
        echo "To use another one, add PORT=..., for example: make flash PORT=/dev/cu.usbserial-110"
    fi
    exit 0
fi

if [ -n "${1:-}" ]; then
    [ -e "$1" ] && { echo "$1"; exit 0; }
    echo "The port $1 does not exist." >&2
    no_board
    exit 1
fi

if [ "$count" -eq 0 ]; then
    no_board
    exit 1
fi
port=$(printf '%s\n' "$found" | head -n 1)
[ "$count" -gt 1 ] && echo "Several candidates found, using $port. Override with PORT=..." >&2
echo "$port"
