# mdref: the real Machinedrum as a reference

Records single drums from the Machinedrum's own firmware, run in
[gearmulator-md-mm](https://github.com/joelanders/gearmulator-md-mm) (GPL-3.0) on this PC, so that our own drum
models can be measured against them. Nothing of it goes into the app: neither the emulator nor any recording.

**Needed file:** `food/roms/elektron_sps1-1uw_os1.63.bin`, 8388608 bytes, SHA-1
`a872a2f3527063673d6ea6d3080c4c62ef0cadc1`. Never in git.

    ./build.sh
    mkdir -p ~/.cache/twonk-mdref/ref
    echo "bd-low 16 2 p0=0 p1=64 p2=0" | ~/.cache/twonk-mdref/build/mdref ../../../food/roms/elektron_sps1-1uw_os1.63.bin ~/.cache/twonk-mdref/ref > /dev/null

One line per recording: name, machine, seconds, then any knobs as `p<number>=<0-127>`: 0-7 the synthesis page, 8-15
effects, 16-23 routing (p19 delay and p20 reverb sends; set them to 0 for a dry sound). What is not given keeps the
machine's default. Each gives `<name>.f32` (stereo, 32 bit float, 44.1 kHz, the note sent at sample 0) and
`<name>.pbm`, the display with the knobs' names. Starting takes about 6 s, then it runs about three times faster
than real time; run several at once.

| Machines | |
|---|---|
| 1-3 | GND SN NS IM |
| 16-28 | TRX BD SD XT CP RS CB CH OH CY MA CL XC B2 |
| 32-39 | EFM BD SD XT CP RS CB HH CY |
| 48-63 | E12 (Elektron's samples) |
| 64-72 | P-I BD SD MT ML MA RS RC CC HH |
| 80-85 | INP GA GB FA FB EA EB (the audio inputs) |

Also on a job line: `w=<seconds>` of silence before the recorded hit (give it 8 to 14 when DEC is above 100: a hit before
it is played and thrown away, because the first one after loading a machine still carries the machine before), and
`in=<mono .f32>` played into both inputs, for the INP machines.

## Our own models against it

    g++ -O2 -std=c++20 -I../../cells/machina render.cpp -o ~/.cache/twonk-mdref/render
    ~/.cache/twonk-mdref/render ours < jobs; python3 compare.py ref ours <name>...

**TRX BD** (`cells/machina/TrxBass.hpp`, 2026-12-28): each knob alone 0.02 to 0.12 dB in the bands (0.6 with NOIS at 127);
36 random settings of all eight knobs (no number was fitted to them, but they showed which stage to look at) 0.38 dB on
average, where a second hit of the real one is 0.16 dB
from its first because the noise differs. How it is made:

- every drum leaves through the same low cuts (9 Hz two poles, 16 Hz one pole) and a slight roll-off (`OutPath`);
- 287 samples of attack that only STRT and NOIS change, clipped at 0.52 of full scale, then a sine from phase 0;
- PTCH two octaves, 30.5 to 122 Hz; DEC and RDEC exponential times; RAMP a bend by the knob's cube, up to 680 Hz;
- HARM a clipped triangle an octave below, which takes the whole bend and not half of it, summed before the clipper;
- NOIS after the first clipper: loudness in the lower half of the knob, length in the upper;
- CLIP two clippers, before and after the decay, both coming down with the knob.

Cost of the whole emulation on the Pi 4: 165 % of a core idle, 215 % with a pattern, up to 322 %; the mixer DSP alone
115 %. That is why it is a reference here and not a cell.
