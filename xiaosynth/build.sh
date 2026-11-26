#!/usr/bin/env bash
# The Seeed XIAO MIDI Synthesizer (ESP32-C3 + SAM2695) as a MIDI device for the core.
#
#   ./build.sh firmware            build the bridge firmware (PlatformIO, on this machine)
#   ./build.sh flash-on HOST       flash it to the XIAO plugged into HOST (the core Pi); the
#                                  first time, the factory firmware is read back to
#                                  ../resources/xiao-synth-factory.bin before anything is written
#   ./build.sh restore-on HOST     write that factory image back
#   ./build.sh bridge-on HOST      build and install the ALSA bridge service on HOST
#
# esptool runs on HOST from Espressif's standalone aarch64 build, copied to /tmp: nothing is
# installed there for it (PlatformIO's own esptool is an x86-64 binary).
set -euo pipefail

cd "$(dirname "$0")"
PIO=$(command -v pio || echo "$HOME/.platformio/penv/bin/pio")
BUILD=firmware/.pio/build/xiao_esp32c3
FACTORY=../resources/xiao-synth-factory.bin
PORT_GLOB='/dev/serial/by-id/usb-Espressif_*'

ESPTOOL_VERSION=v5.7.0
ESPTOOL_TGZ=$HOME/.cache/esptool-$ESPTOOL_VERSION-linux-aarch64.tar.gz
# esptool (Espressif's standalone aarch64 release, fetched once here) to HOST:/tmp/esptool
send_esptool() {
    local host=$1
    mkdir -p "$(dirname "$ESPTOOL_TGZ")"
    [ -s "$ESPTOOL_TGZ" ] || curl -fsSL -o "$ESPTOOL_TGZ" \
        "https://github.com/espressif/esptool/releases/download/$ESPTOOL_VERSION/esptool-$ESPTOOL_VERSION-linux-aarch64.tar.gz"
    ssh "$host" 'rm -rf /tmp/esptool && mkdir -p /tmp/esptool'
    ssh "$host" 'tar -C /tmp/esptool --strip-components=1 -xzf -' < "$ESPTOOL_TGZ"
}
# esptool on HOST against the XIAO; the bridge lets go of the port first, and comes back after
esptool_on() {
    local host=$1; shift
    ssh "$host" "sudo systemctl stop xiao-midi-bridge 2>/dev/null; port=\$(ls $PORT_GLOB | head -1); [ -n \"\$port\" ] || { echo 'no XIAO on $host'; exit 1; }; \
                 /tmp/esptool/esptool --chip esp32c3 --port \"\$port\" $*; rc=\$?; \
                 systemctl is-enabled -q xiao-midi-bridge 2>/dev/null && sudo systemctl start xiao-midi-bridge; exit \$rc"
}

case "${1:-firmware}" in
    firmware) (cd firmware && "$PIO" run) ;;
    flash-on)
        host=${2:?usage: $0 flash-on HOST}
        (cd firmware && "$PIO" run)
        send_esptool "$host"
        if [ ! -s "$FACTORY" ]; then
            echo "reading the factory firmware back first (4 MB) ..."
            esptool_on "$host" "read-flash 0 0x400000 /tmp/xiao-factory.bin"
            scp -q "$host:/tmp/xiao-factory.bin" "$FACTORY"
            echo "saved $FACTORY"
        fi
        boot_app0=$(ls "$HOME"/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin)
        scp -q "$BUILD/bootloader.bin" "$BUILD/partitions.bin" "$BUILD/firmware.bin" "$boot_app0" "$host:/tmp/esptool/"
        esptool_on "$host" "--baud 921600 write-flash -z 0x0 /tmp/esptool/bootloader.bin 0x8000 /tmp/esptool/partitions.bin \
                            0xe000 /tmp/esptool/boot_app0.bin 0x10000 /tmp/esptool/firmware.bin"
        ;;
    restore-on)
        host=${2:?usage: $0 restore-on HOST}
        [ -s "$FACTORY" ] || { echo "no $FACTORY"; exit 1; }
        send_esptool "$host"
        scp -q "$FACTORY" "$host:/tmp/esptool/factory.bin"
        esptool_on "$host" "--baud 921600 write-flash 0x0 /tmp/esptool/factory.bin"
        ;;
    bridge-on)
        host=${2:?usage: $0 bridge-on HOST}
        scp -q bridge/xiao-midi-bridge.c bridge/xiao-midi-bridge.service "$host:/tmp/"
        ssh "$host" 'cd /tmp && gcc -O2 -Wall -Wextra -o xiao-midi-bridge xiao-midi-bridge.c -lasound \
            && sudo install -m 755 xiao-midi-bridge /usr/local/bin/ \
            && sudo install -m 644 xiao-midi-bridge.service /etc/systemd/system/ \
            && sudo systemctl daemon-reload && sudo systemctl enable --now xiao-midi-bridge \
            && sleep 1 && systemctl --no-pager status xiao-midi-bridge | head -6'
        ;;
    *) sed -n '2,12p' "$0"; exit 1 ;;
esac
