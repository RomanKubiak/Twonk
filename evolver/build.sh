#!/usr/bin/env bash
# Build the Evolver simulation.
#   ./build.sh                           host tests (no board needed)
#   ./build.sh firmware [BOARD]          firmware through PlatformIO; BOARD teensy41 (default) or teensy40
#   ./build.sh upload [BOARD]            build and flash a Teensy attached to this machine
#   ./build.sh upload-on HOST [BOARD]    build here, flash the Teensy attached to HOST (e.g. the core); BOARD may be
#                                        teensy40_check: the audio boards' hardware check (src/teensy/check)
#   ./build.sh clean                     remove build outputs
#
# upload-on copies the .hex over and runs teensy_loader_cli there; a Teensy still running
# this firmware is told to reboot into its loader first (its serial port opened at 134
# baud), so the program button is only needed when it is not.
set -euo pipefail

cd "$(dirname "$0")"
PIO=$(command -v pio || echo "$HOME/.platformio/penv/bin/pio")

case "${1:-test}" in
    test)     make -C test ;;
    firmware) "$PIO" run -e "${2:-teensy41}" ;;
    upload)   "$PIO" run -e "${2:-teensy41}" -t upload ;;
    upload-on)
        host=${2:?usage: $0 upload-on HOST [teensy41|teensy40]}
        board=${3:-teensy41}
        mcu=$(echo "${board%%_*}" | tr '[:lower:]' '[:upper:]')   # teensy40, teensy40_check -> TEENSY40
        "$PIO" run -e "$board"
        scp -q ".pio/build/$board/firmware.hex" "$host:/tmp/evolver-$board.hex"
        # A board running this firmware (USB MIDI + serial) reboots into its loader when its
        # serial port is opened at 134 baud, the Teensy convention; -w then waits for it.
        # The write is retried: the Pi 3's USB controller drops a transfer now and then.
        ssh "$host" "for p in /dev/serial/by-id/*Teensy*; do [ -e \"\$p\" ] && stty -F \"\$p\" 134 2>/dev/null; done;                      for try in 1 2 3; do teensy_loader_cli --mcu=$mcu -w -v /tmp/evolver-$board.hex && exit 0; sleep 1; done; exit 1"
        ;;
    clean)    make -C test clean; rm -rf .pio ;;
    *)        sed -n '2,8p' "$0"; exit 1 ;;
esac
