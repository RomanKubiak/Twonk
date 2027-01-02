#!/bin/sh
# The firmwares of the AVR cell, from their C: every *.c here (or those named) becomes the .hex beside it, which the cell carries and
# an Arduino Uno or Nano can be flashed with. The .hex files are in git: only who changes a program needs this.
set -e
cd "$(dirname "$0")"
podman build -q -t twonk-avr-build . > /dev/null
[ $# -gt 0 ] || set -- *.c
podman run --rm -v "$PWD":/p:Z -w /p twonk-avr-build sh -c '
one() {
    n=${1%.c}
    avr-gcc -mmcu=atmega328p -DF_CPU=16000000UL -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-unused-function -ffunction-sections -Wl,--gc-sections -o /tmp/$n.elf $1 &&
    avr-objcopy -O ihex -R .eeprom /tmp/$n.elf $n.hex &&
    echo "$n: $(avr-size /tmp/$n.elf | tail -1 | { read t d b r; echo "$((t + d)) bytes of flash, $((d + b)) of RAM"; })" || touch /tmp/failed
}
for c in "$@"; do one "$c" & done
wait
[ ! -e /tmp/failed ]' sh "$@"
