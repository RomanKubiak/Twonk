#!/usr/bin/env bash
# Flash build/groovecan.uf2 to a board in BOOTSEL mode (hold BOOTSEL while plugging in USB).
# Uses host picotool if installed, otherwise copies to the RPI-RP2 mass-storage drive.
set -euo pipefail

cd "$(dirname "$0")"
UF2=build/groovecan.uf2
[ -f "$UF2" ] || { echo "no $UF2 - run ./build.sh first" >&2; exit 1; }

if command -v picotool >/dev/null; then
    picotool load -v -x "$UF2"
    exit
fi

mnt=$(findmnt -rn -o TARGET -S LABEL=RPI-RP2 2>/dev/null || true)
[ -n "$mnt" ] || { echo "RPI-RP2 drive not mounted - is the board in BOOTSEL mode?" >&2; exit 1; }
cp "$UF2" "$mnt"/ && sync
echo "flashed via $mnt"
