#!/usr/bin/env bash
# Flash build/odyssey.uf2.
#   ./flash.sh                 flash a board attached to this machine
#   ./flash.sh atom@groovecan  copy the UF2 over and flash the board attached to that host
#
# A board already running this firmware is rebooted to BOOTSEL over USB by
# picotool (src/UsbReset.cpp provides the reset interface), so the BOOTSEL
# button is only needed the first time, or after flashing firmware without it.
# Failing that, hold BOOTSEL while plugging in and the UF2 is copied to the
# RP2350 mass-storage drive.
set -euo pipefail

cd "$(dirname "$0")"
UF2=build/odyssey.uf2
# picotool only scans Raspberry Pi VIDs by default; point it at ours
SELECT="--vid 0xcafe --pid 0x4005"
[ -f "$UF2" ] || { echo "no $UF2 - run ./build.sh first" >&2; exit 1; }

# Two steps, because the board changes identity in between: ask the running
# firmware to reboot (it answers to our own VID:PID, which picotool does not
# scan by default), then load into the board now in BOOTSEL as 2e8a:*.
# Every picotool call gets a timeout. A board can answer `reboot` while `info`
# hangs - which happened, and without a timeout the poll below waited for ever
# instead of going on to the load that would have worked.
boot_then_load() {
    local run="$1"
    $run timeout 15 picotool reboot -u -f $SELECT >/dev/null 2>&1 || true
    local i=0
    while [ $i -lt 20 ]; do
        $run timeout 5 picotool info >/dev/null 2>&1 && break
        sleep 0.5
        i=$((i + 1))
    done
    # -v reads the flash back, which hangs on a board whose `info` hangs, so the
    # load is tried plain if the verifying one does not finish.
    $run timeout 120 picotool load -v -x "$2" || $run timeout 120 picotool load -x "$2"
}

if [ $# -ge 1 ]; then
    host=$1
    scp -q "$UF2" "$host":/tmp/odyssey.uf2
    ssh "$host" "$(declare -f boot_then_load); SELECT='$SELECT'; boot_then_load 'sudo' /tmp/odyssey.uf2"
    exit
fi

if command -v picotool >/dev/null; then
    boot_then_load "" "$UF2"
    exit
fi

mnt=$(findmnt -rn -o TARGET -S LABEL=RP2350 2>/dev/null || findmnt -rn -o TARGET -S LABEL=RPI-RP2 2>/dev/null || true)
[ -n "$mnt" ] || { echo "no BOOTSEL drive mounted - hold BOOTSEL while plugging the board in" >&2; exit 1; }
cp "$UF2" "$mnt"/ && sync
echo "flashed via $mnt"
