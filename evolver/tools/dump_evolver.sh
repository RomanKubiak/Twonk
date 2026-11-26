#!/usr/bin/env bash
# Dump a real Evolver attached to HOST (the core) and build its waveshapes and programs into
# the Teensy firmware: both instances then start with the hardware's own sounds.
#
#   tools/dump_evolver.sh HOST [RAWMIDI] [--out ALSAPORT] [--listen]
#
# RAWMIDI is the raw MIDI device the Evolver's MIDI OUT comes in on, default the first of a
# CH345 or ESI RoMIO interface (/dev/snd/midiC<card>D0). --out names the ALSA port wired to the
# Evolver's MIDI IN when it is not that device's first output - the RoMIO's OUT 2 is hw:<card>,0,1.
# The Evolver needs Global MIDI Rec = ALL and MIDI Xmit = ALL (Main row 2, knobs 5 and 6) and
# Poly Chain OFF. 2026-11-26: through the RoMIO on the core (IN 1, OUT 2), 128 waveshapes and
# 512 programs in about eight minutes.
# --listen: no requests, the programs as the Evolver's own MIDI Dump ALL sends them (knob 8).
#
# Results: ../resources/Evolver_Waveshapes.syx and Evolver_Programs.syx, regenerated
# src/RomWaveshapes.cpp and src/FactoryPrograms.cpp; then ./build.sh and
# ./build.sh upload-on HOST.
set -euo pipefail

cd "$(dirname "$0")/.."
host=${1:?usage: $0 HOST [RAWMIDI] [--listen]}
shift
dev=""
flags=""
while [ $# -gt 0 ]; do
    case "$1" in
        --out) flags="$flags --out $2"; shift ;;
        --*) flags="$flags $1" ;;
        *) dev=$1 ;;
    esac
    shift
done
if [ -z "$dev" ]; then
    dev=$(ssh "$host" 'for c in /proc/asound/card*; do grep -q -E "CH345|ROMIO" $c/id $c/midi0 2>/dev/null && echo /dev/snd/midiC${c##*card}D0 && break; done')
    [ -n "$dev" ] || { echo "no CH345 or RoMIO on $host; name the raw MIDI device"; exit 1; }
fi
echo "dumping through $host:$dev"
scp -q tools/evolver_dump.py "$host:/tmp/evolver_dump.py"
ssh "$host" "rm -rf /tmp/evodump && mkdir -p /tmp/evodump && python3 -I /tmp/evolver_dump.py $dev /tmp/evodump $flags" || true
res=../resources
got=0
for f in Evolver_Waveshapes.syx Evolver_Programs.syx; do
    if scp -q "$host:/tmp/evodump/$f" "$res/$f" 2>/dev/null; then echo "saved $res/$f"; got=1; fi
done
[ $got = 1 ] || { echo "nothing came back"; exit 1; }

if [ -s $res/Evolver_Waveshapes.syx ]; then
    g++ -std=c++17 -O1 -Iinclude -o /tmp/waveshape_gen tools/waveshape_gen.cpp src/SysEx.cpp src/Params.cpp
    /tmp/waveshape_gen $res/Evolver_Waveshapes.syx > src/RomWaveshapes.cpp.new && mv src/RomWaveshapes.cpp.new src/RomWaveshapes.cpp
fi
if [ -s $res/Evolver_Programs.syx ]; then
    g++ -std=c++17 -O1 -Iinclude -o /tmp/factory_gen tools/factory_gen.cpp src/SysEx.cpp src/Params.cpp
    /tmp/factory_gen "the Evolver's own programs (tools/dump_evolver.sh), the DSI factory set where a slot did not come" \
        resources/Evolver_Programs_All_3-0.syx $res/Evolver_Programs.syx \
        > src/FactoryPrograms.cpp.new && mv src/FactoryPrograms.cpp.new src/FactoryPrograms.cpp
fi
echo "regenerated; ./build.sh to test, ./build.sh upload-on $host to flash"
