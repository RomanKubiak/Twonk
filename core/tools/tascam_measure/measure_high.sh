#!/bin/sh
# The HIGH band through the core's own path (hwset: the driver, then usbfs with the 0x20 offset),
# swept against a flat take, white noise from the Evolver into IN 9.
set -u
SYSEX="$1"
CH=8
C=$(grep -i US16x08 /proc/asound/cards | head -1 | awk '{print $1}')
EVO=$(amidi -l | awk '/ROMIO MIDI 2/{print $2; exit}')
D=$HOME/tascam_measure
cd "$D" || exit 1
g++ -O2 -std=c++17 -o analyse analyse.cpp || exit 1
g++ -O2 -std=c++17 -I. -o hwset hwset.cpp Tascam.cpp -lasound -lpthread || exit 1
rec() { arecord -q -D "hw:$C,0" -c 16 -f S16_LE -r 48000 -d 2 "$D/take.wav"; }
sudo systemctl stop groovecan; sleep 1.5
amidi -p "$EVO" -S "$SYSEX"; sleep 0.6
amidi -p "$EVO" -S "90 30 64"; sleep 0.8
./hwset > /dev/null; rec; cp take.wav flat.wav
for v in 0 3 6 9 12 15 18 21 24 27 31; do
    ./hwset $CH 4 1 $CH 13 24 $CH 14 $v | grep -v "^tascam: US"; rec; echo "HIGH f=$v  $(./analyse eq flat.wav take.wav $CH)"
done
./hwset > /dev/null
amidi -p "$EVO" -S "80 30 00"
sudo systemctl start groovecan
