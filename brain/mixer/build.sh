#!/usr/bin/env bash
# Build the twonk mixer (Teensy 4.1 on two 8x8 audio boards).
#   ./build.sh                           host tests (no board needed)
#   ./build.sh firmware [ENV]            firmware through PlatformIO; ENV teensy41 (44.1 kHz, default) or teensy41_48k
#   ./build.sh upload [ENV]              build and flash a Teensy attached to this machine
#   ./build.sh upload-on HOST [ENV]      build here, flash the Teensy attached to HOST (e.g. the core)
#   ./build.sh debug HOST COMMAND        a debug command to the mixer on HOST (? lists them), its answer from the journal
#   ./build.sh clean                     remove build outputs
set -euo pipefail

cd "$(dirname "$0")"
PIO=$(command -v pio || echo "$HOME/.platformio/penv/bin/pio")

case "${1:-test}" in
    test)     make -C test ;;
    firmware) "$PIO" run -e "${2:-teensy41}" ;;
    upload)   "$PIO" run -e "${2:-teensy41}" -t upload ;;
    upload-on)
        host=${2:?usage: $0 upload-on HOST [teensy41|teensy41_48k]}
        env=${3:-teensy41}
        "$PIO" run -e "$env"
        scp -q ".pio/build/$env/firmware.hex" "$host:/tmp/mixer-$env.hex"
        # a board running this firmware reboots into its loader when its serial port is opened at 134 baud
        ssh "$host" "for p in /dev/serial/by-id/*twonk_mixer* /dev/serial/by-id/*groovecan_mixer*; do [ -e \"\$p\" ] && stty -F \"\$p\" 134 2>/dev/null; done;
                     for try in 1 2 3; do teensy_loader_cli --mcu=TEENSY41 -w -v /tmp/mixer-$env.hex && exit 0; sleep 1; done; exit 1"
        ;;
    debug)
        host=${2:?usage: $0 debug HOST COMMAND}
        # the console service reads the port into the journal; the answer is taken from there
        ssh "$host" "since=\$(date +%s); for p in /dev/serial/by-id/*twonk_mixer*; do [ -e \"\$p\" ] || { echo no mixer; exit 1; }; echo '${3:-?}' > \"\$p\"; done;
                     sleep 5; journalctl -t mixer --no-pager -o cat --since @\$since"
        ;;
    clean)    make -C test clean; rm -rf .pio ;;
    *)        sed -n '2,8p' "$0"; exit 1 ;;
esac
