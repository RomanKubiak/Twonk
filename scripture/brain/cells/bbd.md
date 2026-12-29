# bbd: the BBD insert

[![Listen: BBD, Juno-106 Chorus I+II](../../manual/sounds/fx-bbd.avif)](../../manual/sounds/fx-bbd.webm)

The BBD insert type runs through this cell (see [cells.md](../cells.md)): a bucket-brigade delay
modelled as the chip works (a clock moves charges through STAGES buckets, the filters held under
half the clock, a compander round it): a chorus as it starts, a flanger with FEEDBACK and a short
TIME, an echo with a long one, dark and gritty on few stages. Until 2026-12-14 it ran inside the
core (`fx::Slot`); the chip moved into the cell unchanged.

| Part | Where |
|---|---|
| The cell: values, TIME's glide, texts, meters | [brain/src/MIXER/BBD/main.cpp](../../../brain/src/MIXER/BBD/main.cpp) |
| The chip: `bbd::Unit` | [brain/src/MIXER/BBD/BucketBrigade.hpp](../../../brain/src/MIXER/BBD/BucketBrigade.hpp), [BucketBrigade.cpp](../../../brain/src/MIXER/BBD/BucketBrigade.cpp) (not `Bbd.hpp`: the odyssey limb has one of that name on the include path) |
| Tests | [test_bbd.cpp](../../../brain/test/test_bbd.cpp) (the chip on the bench: the delay, the highs against the clock, TIME swept), [test_spring_cell.cpp](../../../brain/test/test_spring_cell.cpp) (the cell against the chip, TIME's glide) |

It describes itself as `delay`, a stereo pair in and out, and has a rack strip and a full view
([panel.lua](../../../brain/src/MIXER/BBD/panel.lua), [the rack strips](../cells.md#the-rack-strips)).
Both draw the buckets, a charge in each and its colour the clock's phase it moves on.

## Values

| Value | Group | What it does |
|---|---|---|
| TIME | CHIP | 0.5 ms .. 1 s (no shorter than the stages allow: four ticks a sample) |
| STAGES | CHIP | 256, 512, **1024** (an MN3007), 2048, 4096 buckets |
| FEEDBACK | CHIP | -95 .. +95 %, none at half way |
| AGE | CHIP | What the years do: leak, noise, the clock's bleed, the filters' slack |
| DRIVE | CHIP | Into the chip, soft-clipped as it clips |
| RATE, DEPTH, SPREAD | LFO | The triangle LFO on TIME (0.02 .. 20 Hz), how far it swings, the right chain's phase behind the left's (0 .. 180°) |
| TONE, MIX | OUT | The filters' ceiling (1.5 .. 15 kHz) and the wet share |

## TIME glides

Each block, TIME runs from where the last block ended to its new value, sample by sample, so a
knob turned or the core's modulation (one value a block, see Modulation in cells.md) bends the
pitch as a turned BBD clock does, without steps. In the core the mod matrix could move TIME at
audio rate; as a cell it moves it at block rate, glided: modulation far above the block rate
(about 190 Hz at 256 frames) is lost.

## Presets

[presets.txt](../../../brain/src/MIXER/BBD/presets.txt) is embedded in the cell. It lists:
- choruses: JUNO-106 CHORUS I, II and I+II, DIMENSION WIDE, COMPACT CHORUS, LUSH ENSEMBLE;
- flangers: CLASSIC, NEGATIVE, JET and STEREO;
- VIBRATO (all wet);
- two echoes on 4096 stages: SLAPBACK and DARK ECHO.

The Juno-106 ones follow its chorus as it is commonly measured:
- an MN3009, so 256 stages;
- a triangle LFO at 0.513 Hz for I and 0.863 Hz for II;
- the delay swept from 1.66 to 5.35 ms;
- the right side's LFO opposite the left's (SPREAD full);
- dry and wet even, and no feedback.

I+II is the fast, shallow one: 9.75 Hz, 3.22 to 3.56 ms. `test_spring_cell` checks that I and II
sweep 1.66 to 5.35 ms at their rates, and runs every preset on noise to check it stays stable.

## Meters

`in` and `out`: the peaks of both channels since the core last took them.

## Sessions from before the cell

A session saved with the old BBD brings the insert type back, as the cell with its defaults: the
old slot's values are not carried over.
