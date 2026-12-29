# grains: the GRAINS insert

[![Listen: GRAINS, Octave Shimmer](../../manual/sounds/fx-grains.avif)](../../manual/sounds/fx-grains.webm)

A live granulator in an insert slot (see [cells.md](../cells.md)): the last ten seconds of the signal
are kept, and played back in up to 24 short grains at once, from anywhere in them, at other pitches,
backwards, scattered, or frozen.

It is after [Boris](https://github.com/glesdora/boris-granular-station) (commit 4b2367e, 2025-08-29), a
plugin exported from RNBO: its density law, the dice each grain throws, its envelopes, the freeze and
the note grid, written anew without the RNBO runtime. Boris is under the **GPL v3**, and so is this cell
([Granulator.hpp](../../../brain/src/MIXER/GRAINS/Granulator.hpp), Granulator.cpp, main.cpp), a program of its
own.

| Part | Where |
|---|---|
| The cell: values, texts, meters | [brain/src/MIXER/GRAINS/main.cpp](../../../brain/src/MIXER/GRAINS/main.cpp) |
| The granulator: `grains::Granulator` | [brain/src/MIXER/GRAINS/Granulator.hpp](../../../brain/src/MIXER/GRAINS/Granulator.hpp), [Granulator.cpp](../../../brain/src/MIXER/GRAINS/Granulator.cpp) |
| Tests | [test_grains.cpp](../../../brain/test/test_grains.cpp) (the envelopes, pitch and direction, POSITION, FREEZE, the clock and the grid, the limiter, the cell against the granulator) |

It describes itself as `granular`, a stereo pair in and out, and has a rack strip and a full view
([panel.lua](../../../brain/src/MIXER/GRAINS/panel.lua), [the rack strips](../cells.md#the-rack-strips)).
The strip has nine of its values and FREEZE, SYNC and MUTE, the full view all 22; DENSITY is grey while
SYNC is on, where it does nothing.

## Values

Boris's name for each is in brackets.

| Value | Group | What it does |
|---|---|---|
| DENSITY (den) | START | Grains a second, fewer of long ones: up to 40 of 20 ms, 33 of 200 ms, 5 of 2 s |
| CHANCE (cha) | START | How many of them are really played |
| JITTER (rdl) | START | Each may start late, by up to the time between two |
| SYNC, NOTE, RHYTHM (syc, tmp, rtm) | START | The grains start on the transport's grid, 1/64 .. 1/1, straight, dotted or triplet, in place of DENSITY |
| MUTE (mut) | START | No new grains; those under way end |
| LENGTH (len) | GRAIN | 20 ms .. 2 s of the past per grain; shifted up it is over sooner, down later |
| LEN RND (rle) | GRAIN | Each up to so much shorter |
| SHAPE (env) | GRAIN | The envelope: PLUCK (a quick attack), BELL, SWELL (a ramp that stops short), and all between |
| SPREAD (pwi) | GRAIN | Each thrown to a side |
| VOL RND (rvo) | GRAIN | Each up to so much quieter |
| POSITION (cpo) | PAST | How far back they play from, 0 .. 10 s |
| DRIFT (drf) | PAST | ... and up to so much further, finer near the bottom |
| FREEZE (frz) | PAST | The past stands still: the same ten seconds, for as long as it is on |
| PITCH (psh) | PITCH | -24 .. +24 semitones |
| PITCH RND (rpt) | PITCH | Each up to so much higher, an octave at most |
| REVERSE (frp) | PITCH | How many play backwards |
| GAIN (gai) | OUT | Into the history |
| FEEDBACK (fdb) | OUT | The grains back into it, 90 % at most |
| LEVEL (wet) | OUT | The grains, after their limiter |
| MIX | OUT | Their share; **50 %** |

All can be modulated like any cell's values; POSITION under a slow LFO scans the past.

## How it works

The input goes into a ring of stereo frames, and each grain reads it from its own place at its own
speed, with linear interpolation and its envelope over it. The grains add no delay: at POSITION 0 they
read what is being written. A grain shifted up starts as far back as it will gain on the writing, so it
never overtakes it. After FREEZE the recording runs on for 2 s, out of reach of new grains, for those
under way. Many grains in step add up, so a limiter (2 ms ahead) holds them under full scale, and
FEEDBACK is taken after it and cannot run away.

On the Pi 4 it takes 0.5 % of a core as it starts (26 us a block of 256 frames) and 1.8 % with all 24 grains
(0.25 ms at worst). The history is 8 MB, locked in memory, per slot.

## Where it differs from Boris

- Stereo: Boris records the sum of both sides.
- SPREAD throws to both sides, and one at the centre is as loud as one thrown out is on its side (Boris
  adds its random to one side only).
- FEEDBACK is taken after the limiter, 64 frames late (Boris: before it, left side only, a block late).
- LENGTH's knob is logarithmic and PITCH's in semitones; MIX is new (Boris has the grains only).
- With the transport stopped the grid goes on at the tempo, as the core's beat does.
