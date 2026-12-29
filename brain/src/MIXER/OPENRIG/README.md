# openrig/ — OpenRig's distortion pedals, as a cell

This cell is **GPL-3.0-or-later** (`LICENSE`). Read this before moving any of it anywhere else.

## Where it comes from

[OpenRig](https://github.com/Siryu6/OpenRig) is a pedalboard host written in Rust. It has no
distortion code of its own: the sound comes from neural captures (NAM files, through NeuralAudio) and
from its LV2 effects, [openrig-fx](https://github.com/Siryu6/openrig-fx) by the OpenRig FX
contributors, GPL-3.0-or-later, which it pins at **v0.4.0** (commit
`47b8e7b9b47f4f36fc419418ade265e7cc873654`). This cell is a port to C++ of that version's three
distortions and of the parts they need:

| Here | Upstream |
|---|---|
| `orx::GreenDrive` | `plugins/greendrive/src/{circuit,green}.rs` (OR Green Drive) |
| `orx::Drive` | `plugins/drive/src/drive.rs` (OR Drive) |
| `orx::BlackDist` | `plugins/blackdist/src/{circuit,black}.rs` (OR Black Dist) |
| `Dsp.hpp`, `Dsp.cpp` | `crates/orx-dsp` (half-band oversampling, ADAA, diode pairs, capacitors, filters, smoothing) |
| the presets in `panel.lua` | each plugin's `src/info.rs` |

The Rust was not vendored, as the brain's build has no Rust. The arithmetic keeps upstream's order
and precision, so the port can be compared with upstream's own reference renders
(`tests/golden/*.wav`, one for each of the 17 presets). On x86-64, 14 of them come out bit for bit
and the other three within 2.4e-10; upstream allows itself 2e-5. `brain/test/openrig_golden.inc`
holds every 480th sample of each, and `test_openrig` checks them.

`main.cpp` and `panel.lua` are Twonk's: the board the three stand on, the footswitches, the second
channel, INPUT and MIX, and the panel, drawn after upstream's faceplates. They are under the same
licence, as they are part of the same program.

## What was left out

The host, the neural captures (NAM) and their runtime, the amplifier and the rest of the LV2 effects.

## Why it is a cell, and why that matters

As `src/DRUMS/GEONKICK/README.md` explains at length: a cell is a process of its own that the core talks
to through a general contract, so the GPL covers this folder and the program built from it. If any of
this were linked into the core, the whole core would have to be distributed under GPL-3.0. So:
**nothing in this folder may be added to the `twonk` target.**
