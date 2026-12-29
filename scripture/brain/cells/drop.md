# drop: the DROP insert

[![Listen: DROP, Octave Down on a guitar](../../manual/sounds/fx-drop.avif)](../../manual/sounds/fx-drop.webm)

A drop-tune pedal in an insert slot, after the DigiTech Drop (see [cells.md](../cells.md)): the whole
signal, chords and all, shifted down by semitones or octaves (or up, to one octave), with a switch
to kick it in and a glide for dives. It is lo-fi on purpose: a delay line with a crude converter in
front, no FFT.

| Part | Where |
|---|---|
| The cell: values, texts, meters | [brain/src/MIXER/DROP/main.cpp](../../../brain/src/MIXER/DROP/main.cpp) |
| The shifter: `drop::Shifter` | [brain/src/MIXER/DROP/DropShifter.hpp](../../../brain/src/MIXER/DROP/DropShifter.hpp), [DropShifter.cpp](../../../brain/src/MIXER/DROP/DropShifter.cpp) |
| Tests | [test_drop.cpp](../../../brain/test/test_drop.cpp) (the pitch, the splices, the switch and the glide, the crush, the cell against the shifter) |

It describes itself as `pitch`, a stereo pair in and out, and has a rack strip and a full view
([panel.lua](../../../brain/src/MIXER/DROP/panel.lua), [the rack strips](../cells.md#the-rack-strips)).
The strip shows the semitones on a display; STEP and SPLICE are in the full view only.

## Values

| Value | Group | What it does |
|---|---|---|
| SHIFT | PITCH | -24 .. +12 semitones, **-12** |
| FINE | PITCH | -50 .. +50 cents |
| STEP | PITCH | **SEMI**: SHIFT in whole semitones, also under modulation; FREE: anywhere between |
| DROP | PEDAL | The footswitch: OFF goes back to no shift, at GLIDE's speed |
| GLIDE | PEDAL | How long an octave takes, up to 2 s; at 0 the pitch is there within the block |
| WINDOW | SPLICE | 10 .. 100 ms, **40**: how far the read head may drift. Short is tight and rough, long is smoother and later |
| SPLICE | SPLICE | **SMART** looks for the jump that carries the wave on; RAW jumps a whole window each time and warbles |
| RATE | LOFI | The converter's clock, 2 .. 48 kHz, **24**; OFF at the top. Nothing filters before it, so highs fold back |
| BITS | LOFI | 4 .. 16, **12**; OFF at the top |
| TONE | OUT | A low-pass on the shifted sound, 400 Hz .. 16 kHz |
| MIX | OUT | The shifted share: 50 % with SHIFT at -12 is the pedal's OCT + DRY |

DROP, SHIFT and GLIDE can be modulated like any cell's values, so a pad or a MIDI pedal
can be the footswitch.

## How it works

Both channels go into a delay line, read by one head at the pitch's speed. Reading slower than the
writing, the head falls behind; once it is a WINDOW late it jumps ahead, with a crossfade a fifth of
the window long (shifting up, it catches up and jumps back). SMART compares 8 ms of the wave at every
jump from 0.4 to 1 window, on every fourth sample first and then to the sample, and takes the best
correlation: a steady note goes on without a seam, and a chord mostly does. With no shift for 50 ms
(DROP off, or SHIFT and FINE at 0) the input passes untouched, with no delay and no crush.

The shifted sound is late by where the head is: between 0 and WINDOW, so about half of it on average.

On the Pi 4 it takes about 0.5 % of a core (28 us a block of 256 frames an octave down; 0.15 ms, or 0.26 with
the longest WINDOW, in the block that searches for a jump).

## Why not Rubber Band

Its three real-time plugins were timed on the Pi 4 first (2026-12-16; stereo, 48 kHz, 256-frame blocks,
built-in FFT in single precision, the share of one core):

| Engine | No shift | +7 semitones | -12 | Longest block | Delay |
|---|---|---|---|---|---|
| R2 | 9 % | 30 % | 12 % | 1.3 .. 3 ms | 171 ms |
| R3 | 47 % | 76 % | 38 % | 4 .. 7 ms | 171 ms |
| R3 Live | 20 % | 22 % | 21 % | 2.8 .. 3 ms | 55 ms |

A cell has 3.2 ms for a block, shared with the others waited for in it. R3 does not fit, and the
other two come close to it alone, with a delay too long to play through, for a cleaner sound than was
wanted.
