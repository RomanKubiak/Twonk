#!/usr/bin/env bash
# The Seeed XIAO MIDI Synthesizer (SAM2695, with a XIAO ESP32-S3 or ESP32-C3) as a MIDI device for
# the core. CHIP=s3 (the default: a USB MIDI device) or CHIP=c3 (a serial port and the bridge).
#
#   ./build.sh firmware            build the firmware (PlatformIO, on this machine)
#   ./build.sh test                the firmware engine's host test (firmware/test, needs g++ and make)
#   ./build.sh flash-on HOST       flash it to the XIAO plugged into HOST (the core Pi); a running
#                                  S3 is sent F0 7D 58 7E F7 first, which restarts it into the
#                                  ROM's download mode. The first time, the factory firmware is
#                                  read back to ../../food/xiao-<chip>-factory.bin before anything
#                                  is written (the C3's: xiao-synth-factory.bin)
#   ./build.sh restore-on HOST     write that factory image back
#   ./build.sh bridge-on HOST      build and install the ALSA bridge service on HOST (C3 only)
#   ./build.sh bridge-off HOST     stop and disable it (an S3 needs none)
#
# esptool runs on HOST from Espressif's standalone aarch64 build, copied to /tmp: nothing is
# installed there for it (PlatformIO's own esptool is an x86-64 binary).
set -euo pipefail

cd "$(dirname "$0")"
PIO=$(command -v pio || echo "$HOME/.platformio/penv/bin/pio")
CHIP=${CHIP:-s3}
case "$CHIP" in
    s3) FACTORY=../../food/xiao-s3-factory.bin; FLASH_SIZE=0x800000 ;;
    c3) FACTORY=../../food/xiao-synth-factory.bin; FLASH_SIZE=0x400000 ;;
    *) echo "CHIP is s3 or c3"; exit 1 ;;
esac
ENV=xiao_esp32$CHIP
BUILD=firmware/.pio/build/$ENV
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
# An S3 running this firmware is a MIDI device, not a serial port: ask it to restart into the ROM's
# download mode (USB serial/JTAG) and wait for that port
to_loader() {
    local host=$1
    ssh "$host" "dev=\$(amidi -l | awk '/XIAO Synth/ {print \$2; exit}'); \
                 if [ -n \"\$dev\" ] && ! ls $PORT_GLOB >/dev/null 2>&1; then \
                     echo \"XIAO Synth at \$dev: to the loader\"; amidi -p \"\$dev\" -S 'F0 7D 58 7E F7'; \
                     for i in \$(seq 50); do ls $PORT_GLOB >/dev/null 2>&1 && break; sleep 0.1; done; \
                 fi"
}
# esptool on HOST against the XIAO; the bridge lets go of the port first, and comes back after
esptool_on() {
    local host=$1; shift
    [ "$CHIP" = s3 ] && to_loader "$host"
    ssh "$host" "sudo systemctl stop xiao-midi-bridge 2>/dev/null; port=\$(ls $PORT_GLOB | head -1); [ -n \"\$port\" ] || { echo 'no XIAO on $host'; exit 1; }; \
                 /tmp/esptool/esptool --chip esp32$CHIP --port \"\$port\" $*; rc=\$?; \
                 systemctl is-enabled -q xiao-midi-bridge 2>/dev/null && sudo systemctl start xiao-midi-bridge; exit \$rc"
}

case "${1:-firmware}" in
    firmware) (cd firmware && "$PIO" run -e "$ENV") ;;
    test) make -C firmware/test ;;
    flash-on)
        host=${2:?usage: $0 flash-on HOST}
        (cd firmware && "$PIO" run -e "$ENV")
        send_esptool "$host"
        if [ ! -s "$FACTORY" ]; then
            echo "reading the factory firmware back first ($FLASH_SIZE bytes) ..."
            esptool_on "$host" "read-flash 0 $FLASH_SIZE /tmp/xiao-factory.bin"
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
    bridge-off)
        host=${2:?usage: $0 bridge-off HOST}
        ssh "$host" 'sudo systemctl disable --now xiao-midi-bridge'
        ;;
    *) sed -n '2,17p' "$0"; exit 1 ;;
esac
