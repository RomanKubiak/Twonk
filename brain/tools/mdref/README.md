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
it is played and thrown away, because the first one after loading a machine still carries the machine before),
`in=<mono .f32>` played into both inputs, for the INP machines, and `s=<hex id>:<parameter>:<value>`, a setting of the
master effects (5d delay, 5e reverb, 5f EQ, 60 dynamix).

mdref turns the master compressor off when it starts (dynamix, MIX at 127). The machine has it on by default, and it hears
the highs most: bright sounds lost up to 10 dB. The TRX drums were tuned on recordings made with it; compared again
without, their figures stayed the same within 0.15 dB.

## Our own models against it

    g++ -O2 -std=c++20 -I../../src/DRUMS/MACHINA render.cpp -o ~/.cache/twonk-mdref/render
    ~/.cache/twonk-mdref/render ours < jobs; python3 compare.py ref ours <name>...

**TRX BD** (`src/DRUMS/MACHINA/TrxBass.hpp`, 2026-12-28): each knob alone 0.02 to 0.12 dB in the bands (0.6 with NOIS at 127);
36 random settings of all eight knobs (no number was fitted to them, but they showed which stage to look at) 0.38 dB on
average, where a second hit of the real one is 0.16 dB
from its first because the noise differs. How it is made:

- every drum leaves through the same low cuts and a slight roll-off (`OutPath`; what they are: see the track effects);
- 287 samples of attack that only STRT and NOIS change, clipped at 0.52 of full scale, then a sine from phase 0;
- PTCH two octaves, 30.5 to 122 Hz; DEC and RDEC exponential times; RAMP a bend by the knob's cube, up to 680 Hz;
- HARM a clipped triangle an octave below, which takes the whole bend and not half of it, summed before the clipper;
- NOIS after the first clipper: loudness in the lower half of the knob, length in the upper;
- CLIP two clippers, before and after the decay, both coming down with the knob.

**The other TRX drums** (2026-12-28; `Trx.hpp` picks one by its machine number, `TrxTonal.hpp`, `TrxNoisy.hpp`, and the
measured response curves in `Curves.hpp`). Mean difference in the bands, for single knobs and pairs, and for 20 random
settings of all knobs each. The random settings were looked at while tuning, so they are not a blind test. Where a drum
is noise, two hits already differ, and no model can come closer than that:

| Drum | Knobs and pairs, dB | Random, dB | Two hits differ by, dB |
|---|---|---|---|
| XT, XC toms and congas | 0.15, 0.11 | 0.32, 0.28 | 0 |
| SD snare | 0.20 | 0.90 | up to 0.8 |
| B2 second bass | 0.82 | 1.48 | 0.15 |
| CL claves | 1.09 | 1.30 | 0 |
| CH, OH hats | 1.29, 1.42 | 1.32, 1.77 | 1.0 (our model against itself) |
| CB cowbell | 1.67 | 2.62 | up to 0.4 |
| RS rimshot | 1.71 | 1.98 | 0.1 (ours) |
| CY cymbal | 1.84 | 2.32 | 0.7 (ours) |
| MA maracas | 2.51 | 3.80 | 1.8 to 4.7 (ours) |
| CP clap | 3.04 | 3.20 | 2.2 to 2.4 (the machine) |

**On the factory kits** (`mdkit.py` reads kits out of a sysex dump; needs `food/roms/MD_presets_1_50.syx_.zip`, never in
git; 16 of its 64 kits are filled): the 46 different TRX settings in them, which nothing was tuned on, came out at 1.37 dB
on average, median 1.19. They showed one fault, since corrected (the tops DTYP lets sag on the toms do not stop at zero
but run through to the other side), after which it is 1.30.

Worst single settings: DAMP on the cowbell (up to 4.9), claves at PTCH 127 (3.4), noise on B2 (3.8), X10 of the maracas
(6.4). What was found:

- **SD**: two sines from phase 0, a drive that falls with the hit, clip; SNAP above 64 adds a band near 1.45 kHz.
- **CP**: four bursts of noise that add up. Loud ones overflow inside the machine and wrap around, which is the crunch at
  high RICH or short RATE (`kClapWrap`); ROOM is a separate tuned noise that starts with the first burst.
- **RS**: one fixed click over a sine that never stops between hits.
- **CB**: two waves through a resonance that starts from rest and rings itself (1365 Hz, lower with ENH); BUMP turns the
  two waves against each other.
- **CH, OH, CY**: six oscillators, 386.87, 432.3, 512.8, 551.25, 760.4 and 848 Hz, square but the lowest, which also has
  even harmonics. RICH of the cymbal is only their mix, and passes through zero for some of them.
- **MA**: single grains through a filter; the rattle builds up over about 8000 samples.

**The EFM drums** (2026-12-28; `Efm.hpp`, `makeDrum` in `Machina.hpp` picks any drum by its machine number). Bands, for
single knobs, for 20 random settings of all knobs, and for the 77 different EFM settings of the factory kits. Nothing was
tuned on the kits but one thing: their first run, at 1.52 on average, showed the clap to be off (3.89), which led to its
modulator's pitch.

| Drum | Single knobs, dB | Random, dB | Factory kits, dB |
|---|---|---|---|
| BD | 0.73 | 1.43 | 0.53 (12) |
| SD | 2.00 | 1.57 | 1.60 (13) |
| XT | 1.79 | 2.19 | 1.17 (15) |
| CP | 2.04 | 1.52 | 2.15 (11) |
| RS | 1.25 | 2.05 | 1.55 (3) |
| CB | 0.67 | 0.92 | 0.75 (4) |
| HH | 1.14 | 1.26 | 0.91 (15) |
| CY | 1.68 | 1.34 | 1.92 (4) |

All 77 together: mean 1.26, median 1.17. Without modulation most knobs are within 0.1 dB, and the plain FM of BD, CB and HH
within 0.8. SD, XT and CP are noise as soon as MOD is up, and there 2.1 to 2.4 dB is what our own model differs by from
itself when it starts a hair elsewhere. How they are made:

- sines at 0.327 of full scale; DEC the same exponential time for all, 2851 samples at 64;
- the modulator's pitch is MFRQ/16 of the carrier's and follows it through the bend; it pushes the carrier's pitch by
  MOD/16 of that pitch (CB half, CP with its modulator at MFRQ/64);
- **SD, XT, CP**: the modulator pushes its own phase by exactly 6 radians, which makes it chaotic: their "noise" is this,
  the same at every hit. MFB of BD turns the same knob from 0 to 2 pi, FB of HH on the carrier, FB of CB and CY 0 to 2.5;
- RAMP: the pitch starts at RAMP/16 of where it ends, so at 0 it rises from standstill, in about 100 samples at RDEC 0;
- HPF: one pole whose coefficient is 1 - HPF/256; CY has a second, lower one; HH is cut at a fixed 6 kHz or so;
- CLIC of XT is the phase its sine starts at, a quarter turn at 127;
- CLPS/8 claps, each cut short by the next, CDEC sets both their time and their distance; the tone runs through;
- SNAP takes up to 82 % of CB's level away within some 250 samples;
- RS shakes the pitch of its two sines with white noise, the snare's rounded off; TREM of HH swings the level, 1 to 59 Hz;
- **CY**: four sines at 1, 1.41, 1.8 and 2.7, with their phase swung, not their pitch, at MFRQ/16 + 1/2, and never quite
  still even with MOD at 0.

Weakest: BD with MFB above 40 (2.0 to 3.7), SD and XT at high MOD (about 3.5), the cymbal of kit 12 (3.3).

**The GND machines** (2026-12-28; `Gnd.hpp`), as near as it gets. On the factory kits' 17 settings: SN 0.03 to 0.5 dB, IM
0.4 and 0.8, NS 1.9 to 3.0, where two noises differ by 2.3 on their own. (Very short SN and very quiet IM settings read
several dB, all of it in what is left below the last audible part; the samples of the hit itself agree to 5 %.)

- **SN**: PTCH an octave every 16 steps from 43.07 Hz; RAMP adds the sample rate times (RAMP/128) squared, which folds
  back from 96 on and nearly stands still at 127; RDEC is 32 times the time DEC has at the same value;
- **NS**: white noise, DEC as in SN: 12 samples at 16, 1381 at 64, 17 s at 127;
- **IM**: two levels one after the other, both upwards: UP and DOWN samples long up to 64, from there 64 + (knob - 64)
  squared; UVAL and DVAL count squared.

**The track effects** (2026-12-28; `TrackEffects.hpp`, parameters 8 to 17 of a job line; `render` applies them). Our EFM
BD at 16 settings with every effect at random, plus a sine through every pair of effects: 0.39 dB on average against the
machine. The 139 different TRX, EFM and GND tracks of the factory kits with their own effect settings (LFO, sends and pan
off): 1.60 dB, median 1.4, nearly what the bare drums have. In the order the signal takes, found with those pairs:

- **AM** (AMD, AMF): ring modulation, x (1 - d + d sin), d = AMD/128, AMF 21.53 Hz a step; starts at its lowest point at
  every hit;
- **EQ** (EQF, EQG): one peak, 632 Hz in the middle, e^0.05408 a step, 15 dB either way; its analogue poles and zeros
  mapped by e^(sT), and wider when it cuts than when it lifts;
- **filter** (FLTF, FLTW, FLTQ): two equal pole pairs cut below BASE and two above BASE + WIDTH, 318 Hz at 64 and
  e^0.0648 a step, up to the sum 128; Q 0.5 to 2.9 for each pair, on both sides. It is never out: at BASE 0 it cuts at
  5 Hz, at 127 it rounds the top. That is most of what `OutPath` was fitted to, and why the drums carry a rounding of their
  own, which `Track` takes off again. Its output is cut at twice full scale;
- **SRR**: a plain hold of 1 + floor(k + k k/256)/8 samples, 24.75 at the top, which runs on from hit to hit;
- **DIST**: a hard clip at 0.261 for 64, e^-0.03264 a step; from 85 on what is left is lifted to 0.132;
- **VOL**: by the square. Two more cuts at 5 and 9 Hz come after all this.

Not looked at yet: pan, sends, LFO. EQF above 112 is only roughly right, and its narrow end was measured in few places.

`Curves.hpp` holds figures measured in a loop: render, compare 21 bands with the recording, correct, again. Setting up a
hit of the clap, hats or cymbal takes about 0.1 ms on this PC, longer on the brain: a cell should do that when a knob
moves, not in the audio thread at each hit.

Cost of the whole emulation on the Pi 4: 165 % of a core idle, 215 % with a pattern, up to 322 %; the mixer DSP alone
115 %. That is why it is a reference here and not a cell.
