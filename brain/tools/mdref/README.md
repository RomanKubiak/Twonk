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

Seen so far (2026-12-28), TRX BD: PTCH is two octaves over the knob, 31 to 121 Hz; the first 285 samples are the same
whatever PTCH, DEC, RAMP, HARM and CLIP say; the level then falls exponentially (time constant 55 ms at DEC 64,
0.36 s at 96, 2.2 s at 127). A first plain model of the body is 19 to 30 dB from the recording.

Cost of the whole emulation on the Pi 4: 165 % of a core idle, 215 % with a pattern, up to 322 %; the mixer DSP alone
115 %. That is why it is a reference here and not a cell.
