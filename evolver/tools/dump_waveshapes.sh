#!/usr/bin/env bash
# Dump all 128 waveshapes from a real Evolver attached to HOST (the core Pi) and build them in.
#
#   tools/dump_waveshapes.sh HOST            list HOST's raw MIDI ports and stop
#   tools/dump_waveshapes.sh HOST PORT       dump through PORT (e.g. hw:3,0,0), then generate
#                                            src/RomWaveshapes.cpp from the result
#
# The Evolver must have MIDI SysEx turned on (Global: MIDI SysEx ON) and be wired both ways:
# its MIDI IN to the port's output (for the requests) and its MIDI OUT to the port's input.
# Request Waveshape Dump answers any of 0 - 127, so the VS ROM shapes 1 - 96 come too.
# The groovecan service holds the MIDI ports, so it is stopped for the dump and started after.
# The dumps land in resources/Evolver_Waveshapes.syx; then flash with ./build.sh upload-on HOST.
set -euo pipefail

cd "$(dirname "$0")/.."
host=${1:?usage: $0 HOST [PORT]}
port=${2:-}
if [ -z "$port" ]; then
    ssh "$host" 'amidi -l'
    echo "run again with the Evolver's port, e.g. $0 $host hw:3,0,0"
    exit 0
fi
out=../resources/Evolver_Waveshapes.syx

# on HOST: stop the app, ask for each shape in turn, keep the 300-byte replies, start the app again
ssh "$host" "bash -s" "$port" <<'REMOTE' > "$out.tmp"
set -u
port=$1
was=0
if systemctl is-active -q groovecan 2>/dev/null; then was=1; sudo systemctl stop groovecan; sleep 1; fi
trap '[ $was = 1 ] && sudo systemctl start groovecan' EXIT
tmp=$(mktemp -d)
ok=0
for n in $(seq 0 127); do
    hex=$(printf '%02X' "$n")
    for try in 1 2 3; do
        rm -f "$tmp/w"
        amidi -p "$port" -S "F0 01 20 01 0B $hex F7" -r "$tmp/w" -t 1 >/dev/null 2>&1 || true
        # a reply is F0 01 20 01 0A nn, 293 packed bytes, F7: 300 bytes (keep only that message)
        if [ -s "$tmp/w" ] && python3 -I - "$tmp/w" "$n" <<'PY'
import sys
d = open(sys.argv[1], "rb").read()
n = int(sys.argv[2])
i = d.find(bytes([0xF0, 0x01, 0x20, 0x01, 0x0A, n]))
if i < 0 or len(d) < i + 300 or d[i + 299] != 0xF7:
    sys.exit(1)
open(sys.argv[1], "wb").write(d[i:i + 300])
PY
        then
            cat "$tmp/w"
            ok=$((ok + 1))
            break
        fi
        sleep 0.3
    done
    printf '\rwaveshape %3d / 128, %3d received' "$((n + 1))" "$ok" >&2
done
echo >&2
rm -rf "$tmp"
[ "$ok" -gt 0 ]
REMOTE

mv "$out.tmp" "$out"
echo "saved $(($(stat -c %s "$out") / 300)) waveshape dumps to $out"
g++ -std=c++17 -O1 -Iinclude -o /tmp/waveshape_gen tools/waveshape_gen.cpp src/SysEx.cpp src/Params.cpp
/tmp/waveshape_gen "$out" > src/RomWaveshapes.cpp.new && mv src/RomWaveshapes.cpp.new src/RomWaveshapes.cpp
echo "src/RomWaveshapes.cpp regenerated; ./build.sh to test, ./build.sh upload-on $host to flash"
