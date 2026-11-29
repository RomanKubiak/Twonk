#!/bin/sh
# The US-16x08's DSP units, measured on the core: white noise from the Evolver (into IN 9),
# each EQ band, Q, gain step and the compressor stepped, a recording a setting, each against a
# flat one (analyse.cpp). Stops the groovecan service while it runs.
#   sh measure.sh "F0 01 20 ... F7"   (the Evolver's noise program, an edit buffer)
set -u
SYSEX="$1"
CH=8                      # IN 9
C=$(grep -i US16x08 /proc/asound/cards | head -1 | awk '{print $1}')
EVO=$(amidi -l | awk '/ROMIO MIDI 2/{print $2; exit}')
D=$HOME/tascam_measure
mkdir -p "$D"; cd "$D" || exit 1
g++ -O2 -std=c++17 -o analyse analyse.cpp || exit 1
set_() { amixer -q -c "$C" cset "name=$1,index=$CH" "$2"; }
rec() { arecord -q -D "hw:$C,0" -c 16 -f S16_LE -r 48000 -d 2 "$D/take.wav"; }
flat() {
    set_ "EQ Switch" off; set_ "Compressor Switch" off
    for b in "EQ Low Volume" "EQ MidLow Volume" "EQ MidHigh Volume" "EQ High Volume"; do set_ "$b" 12; done
}
eqtake() {   # label: the curve against the flat take
    rec; echo "$1  $(./analyse eq flat.wav take.wav $CH)"
}

sudo systemctl stop groovecan; sleep 1.5
amixer -q -c "$C" cset name="DSP Bypass Switch" off
amidi -p "$EVO" -S "$SYSEX"; sleep 0.6
amidi -p "$EVO" -S "90 30 64"; sleep 0.8
flat
rec; cp take.wav flat.wav
echo "flat rms $(./analyse rms flat.wav $CH) dBFS"

set_ "EQ Switch" on
for v in 0 3 6 9 12 15 18 21 24 27 31; do
    flat; set_ "EQ Switch" on; set_ "EQ Low Volume" 24; set_ "EQ Low Frequency" $v; eqtake "LOW  f=$v"
done
for v in 0 6 12 18 24 30 36 42 48 54 63; do
    flat; set_ "EQ Switch" on; set_ "EQ MidLow Volume" 24; set_ "EQ MidLow Q" 2; set_ "EQ MidLow Frequency" $v; eqtake "LMID f=$v"
done
for v in 0 6 12 18 24 30 36 42 48 54 63; do
    flat; set_ "EQ Switch" on; set_ "EQ MidHigh Volume" 24; set_ "EQ MidHigh Q" 2; set_ "EQ MidHigh Frequency" $v; eqtake "HMID f=$v"
done
for v in 0 3 6 9 12 15 18 21 24 27 31; do
    flat; set_ "EQ Switch" on; set_ "EQ High Volume" 24; set_ "EQ High Frequency" $v; eqtake "HIGH f=$v"
done
for q in 0 1 2 3 4 5 6; do
    flat; set_ "EQ Switch" on; set_ "EQ MidHigh Volume" 24; set_ "EQ MidHigh Frequency" 27; set_ "EQ MidHigh Q" $q; eqtake "Q    q=$q"
done
for gv in 0 3 6 9 15 18 21 24; do
    flat; set_ "EQ Switch" on; set_ "EQ MidHigh Volume" $gv; set_ "EQ MidHigh Frequency" 27; set_ "EQ MidHigh Q" 2; eqtake "GAIN g=$gv"
done
flat
set_ "Compressor Ratio" 14; set_ "Compressor Attack" 0; set_ "Compressor Release" 0; set_ "Compressor Volume" 0
set_ "Compressor Switch" on
for t in 32 28 24 20 16 12 8 4 0; do
    set_ "Compressor Threshold Volume" $t; rec; echo "THR  t=$t  rms $(./analyse rms take.wav $CH)"
done
set_ "Compressor Threshold Volume" 8
for r in 0 2 4 6 8 10 12 14; do
    set_ "Compressor Ratio" $r; rec; echo "RAT  r=$r  rms $(./analyse rms take.wav $CH)"
done
set_ "Compressor Ratio" 14
for gv in 0 5 10 15 20; do
    set_ "Compressor Volume" $gv; rec; echo "CGN  g=$gv  rms $(./analyse rms take.wav $CH)"
done
flat
amixer -q -c "$C" cset name="Compressor Threshold Volume",index=$CH 32
amixer -q -c "$C" cset name="Compressor Ratio",index=$CH 0
amidi -p "$EVO" -S "80 30 00"
sudo systemctl start groovecan
