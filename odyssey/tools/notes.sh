#!/bin/sh
# Play notes on the odyssey Pico in a loop, to probe the DAC wiring with a
# scope, a meter or an ear. Run it on the machine the board is plugged into.
#
#   notes.sh              a rising/falling arpeggio, forever
#   notes.sh drone        one note held forever (steady signal to probe)
#   notes.sh drone 3C     hold a particular note (hex MIDI number)
#
# Ctrl-C (or killing it) silences the synth on the way out. Only one note plays
# at a time: a single voice is all the CPU currently allows (see README).
set -u
MODE=${1:-arp}
NOTE=${2:-30}

PORT=$(amidi -l | awk '/odyssey/{print $2}')
[ -n "$PORT" ] || { echo "no odyssey MIDI port - is the board plugged in?" >&2; exit 1; }

silence() {
    for n in 24 30 34 37 3C 40 43 48 "$NOTE"; do amidi -p "$PORT" -S "90 $n 00" 2>/dev/null; done
    amidi -p "$PORT" -S "B0 7B 00" 2>/dev/null      # all notes off
    exit 0
}
trap silence INT TERM HUP

echo "odyssey on $PORT: $MODE. Ctrl-C to stop."
if [ "$MODE" = drone ]; then
    amidi -p "$PORT" -S "90 $NOTE 64"
    while true; do sleep 1; done
fi

# a bar of eighths that is obvious by ear and keeps the data line busy
while true; do
    for n in 30 34 37 3C 40 3C 37 34; do
        amidi -p "$PORT" -S "90 $n 64"
        sleep 0.35
        amidi -p "$PORT" -S "90 $n 00"
        sleep 0.05
    done
done
