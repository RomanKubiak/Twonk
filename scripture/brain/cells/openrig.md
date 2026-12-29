# openrig: the OPENRIG insert

[![Listen: OPENRIG, Tight Metal on a guitar](../../manual/sounds/fx-openrig.avif)](../../manual/sounds/fx-openrig.webm)

Three distortion pedals on one board, GREEN into DRIVE into BLACK (see [cells.md](../cells.md)), from
[OpenRig](https://github.com/Siryu6/OpenRig)'s own effects,
[openrig-fx](https://github.com/Siryu6/openrig-fx) v0.4.0, ported from Rust to C++.

**GPL-3.0-or-later**, as upstream: the licence covers this cell's program and stops there. Nothing in
`src/MIXER/OPENRIG` may be linked into the core ([README](../../../brain/src/MIXER/OPENRIG/README.md)).

| Part | Where |
|---|---|
| The board: values, texts, meters, footswitches, INPUT and MIX | [brain/src/MIXER/OPENRIG/main.cpp](../../../brain/src/MIXER/OPENRIG/main.cpp) |
| The pedals: `orx::GreenDrive`, `orx::Drive`, `orx::BlackDist` | [brain/src/MIXER/OPENRIG/Pedals.hpp](../../../brain/src/MIXER/OPENRIG/Pedals.hpp), [Pedals.cpp](../../../brain/src/MIXER/OPENRIG/Pedals.cpp) |
| What they are made of: oversampling, ADAA, diodes, capacitors, smoothing | [brain/src/MIXER/OPENRIG/Dsp.hpp](../../../brain/src/MIXER/OPENRIG/Dsp.hpp), [Dsp.cpp](../../../brain/src/MIXER/OPENRIG/Dsp.cpp) |
| The panel, and OpenRig's presets | [brain/src/MIXER/OPENRIG/panel.lua](../../../brain/src/MIXER/OPENRIG/panel.lua) |
| Tests | [test_openrig.cpp](../../../brain/test/test_openrig.cpp) (upstream's 17 reference renders, settings at random, the cell against the pedals), the panel in [test_cellui.cpp](../../../brain/test/test_cellui.cpp) |

## The pedals

| Box | What it is | Values |
|---|---|---|
| GREEN | a mid-hump overdrive, its circuit solved at 4x the rate: two diodes in an op-amp's feedback, then the active tone | DRIVE, TONE, TIGHT (the bass let in, from 5 to 700 Hz), LEVEL; CLASSIC, FAT (more bass driven), ASYMMETRIC (two diodes one way) |
| DRIVE | four circuits by how they behave, filters round an anti-aliased curve at 4x | DRIVE, TONE, BASS, LEVEL; BOOST, OVERDRIVE, DISTORTION, FUZZ. A new one fades in over 30 ms |
| BLACK | op-amp hard clipping, its circuit solved at 8x: the op-amp's bandwidth, slew rate and rails, two diodes to ground, a passive filter | DISTORTION, TONE, LEVEL; SILICON, LED, NONE (the op-amp's rails clip) |

INPUT plays all three harder or softer and is taken out again after them, so it changes the dirt more
than the level. MIX is the input against the board. A fresh slot has BLACK on and the others off.

The rack strip has each pedal with its footswitch and three of its knobs, and MIX; the full view has the
pedals whole, each with what it does to a wave, and INPUT ([the rack strips](../cells.md#the-rack-strips)). A
pedal that is off is dim.

The display on top of a pedal in the full view steps through OpenRig's presets for that pedal (its left half back, its
right half on) and reads MANUAL when the values are none of them. A preset leaves the footswitch alone.

## What it costs

A box that is off is not worked out; its footswitch fades over 10 ms and it starts from rest. While both
channels carry the same sound one is worked out and copied; the second joins at the first block they
differ, and leaves after a second of being the same. A second of silence in and out stops the board
until something comes. Denormals are flushed. It adds no delay beyond the filters' own phase.

On the brain (a Pi 4), of one of its four cores and for each channel: GREEN 4 to 5 %, DRIVE 2 to 3 %, BLACK
5 to 9 %; so all three in stereo about a third of a core.

## Against upstream

The arithmetic keeps upstream's order and precision. Each of the 17 presets was rendered whole and
held against upstream's own file: 14 come out bit for bit on x86-64, the other three within 2.4e-10
(upstream allows itself 2e-5). On the Pi 4 all are within 1.1e-6. The repository keeps every 480th sample of each
([openrig_golden.inc](../../../brain/test/openrig_golden.inc)), which the test checks.
