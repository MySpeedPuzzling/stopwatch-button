#!/bin/sh
# Installs or validates the tools this project needs. Safe to run repeatedly.
set -eu

find_pio() {
    command -v pio 2>/dev/null || { [ -x "$HOME/.platformio/penv/bin/pio" ] && echo "$HOME/.platformio/penv/bin/pio"; } || true
}

echo "1/3 Command line developer tools (compiler, make, git, python3)"
if ! c++ --version >/dev/null 2>&1; then
    echo "    Missing. On macOS run this, confirm the dialog, wait, then run 'make setup' again:"
    echo "    xcode-select --install"
    exit 1
fi
echo "    OK"

echo "2/3 PlatformIO: downloads the ESP32 compiler and libraries, builds and flashes the firmware"
if [ -z "$(find_pio)" ]; then
    if command -v brew >/dev/null 2>&1; then
        brew install platformio
    elif command -v pipx >/dev/null 2>&1; then
        pipx install platformio
    else
        echo "    Neither Homebrew nor pipx was found. Install Homebrew from https://brew.sh and try again."
        exit 1
    fi
fi
echo "    OK: $("$(find_pio)" --version)"

echo "3/3 clang-format: keeps the code style consistent (only needed to change the code)"
if ! command -v clang-format >/dev/null 2>&1; then
    if command -v brew >/dev/null 2>&1; then
        brew install clang-format
    else
        echo "    Not found, skipping. Optional: pipx install clang-format==23.1.8"
    fi
fi
command -v clang-format >/dev/null 2>&1 && echo "    OK: $(clang-format --version)"

echo
echo "Done. Next step: make test"
echo "The first build downloads the ESP32 compiler. It needs about 5 GB of free disk space and some patience."
