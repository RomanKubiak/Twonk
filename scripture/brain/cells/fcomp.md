# fcomp: the FCOMP, fourteen compressors in one

[![Listen: FCOMP, FET 76 All Buttons Room](../../manual/sounds/fx-fcomp.avif)](../../manual/sounds/fx-fcomp.webm)

A compressor that can be fourteen of them: clean, a console's bus, FET, optical, tubes, diode bridges, a limiter. After
[FCompressor](https://github.com/Snipet/FCompressor) by Sean Funk (GPL-3.0, and so is this cell). The sound is FCompressor's own library, unchanged; the cell round it, the panel
and the way the values are reached are Twonk's.

| Part | Where |
|---|---|
| The sound | [brain/src/MIXER/FCOMP/upstream/fcdsp](../../../brain/src/MIXER/FCOMP/upstream/fcdsp) |
| The cell | [brain/src/MIXER/FCOMP/main.cpp](../../../brain/src/MIXER/FCOMP/main.cpp), [Model.hpp](../../../brain/src/MIXER/FCOMP/Model.hpp) |
| The panel: rack strip and full view | [brain/src/MIXER/FCOMP/panel.lua](../../../brain/src/MIXER/FCOMP/panel.lua) |
| What each model calls its values, their steps and starts | [brain/src/MIXER/FCOMP/models.lua](../../../brain/src/MIXER/FCOMP/models.lua), written by [tables.cpp](../../../brain/src/MIXER/FCOMP/tables.cpp) |
| 89 presets: each model as it starts, and FCompressor's 75 | [brain/src/MIXER/FCOMP/presets.txt](../../../brain/src/MIXER/FCOMP/presets.txt), written by the same |
| The test | [brain/test/test_fcomp.cpp](../../../brain/test/test_fcomp.cpp) (`make run-test_fcomp`) |
| Licence, updating, the compiler | [brain/src/MIXER/FCOMP/README.md](../../../brain/src/MIXER/FCOMP/README.md) |

## Models

| `mode` | Model | What it is |
|---|---|---|
| 0 | CLEAN | digital: every value free, peak or RMS, up to 20 ms of lookahead, three colours |
| 1 | BUS G | a console's bus compressor: 2, 4, 10 to 1, six attacks, AUTO release |
| 2 | FET 76 | FET, feedback, 20 to 800 µs of attack: INPUT drives a fixed threshold; ALL buttons in |
| 3 | OPTO 2A | a tube unit with a light cell that remembers: PEAK RED. and GAIN |
| 4 | MU 67 | variable-mu tubes: the ratio grows with the level, six time constants, LAT/VERT |
| 5 | DIODE 609 | a diode bridge, compressor and limiter |
| 6 | BUS 25 | VCA, RMS: NEW feeds forward, OLD back; THRUST |
| 7 | BRICKWALL | a limiter with lookahead and a CEILING; TP reads between the samples |
| 8 | OCTO | 1 to 1 up to NUKE, distortion 2 and 3 |
| 9 | CONSOLE E | a console channel's: one knob from 1 to 1 to infinity, FAST or AUTO attack |
| 10 | OPTO 3A | the light cell with transistors: quicker |
| 11 | DIODE 54 | the older diode bridge |
| 12 | MU MASTERING | variable-mu for a whole mix, M/S |
| 13 | OPTO TUBE 1B | light and tube, 0.5 to 300 ms of attack |

## Values

The cell has 28: `mode`; FCompressor's 22 under its own names; `sidechain`, `listen`, `delta`, `quality`, `output`. The 22 are the knob's place, **0 to 1**, and
the model says what that is: 0.5 of `thr` is -18 dB with CLEAN and a mark on PEAK RED. with OPTO 2A. Where the model has steps, it takes
the nearest one. A value the model does not have, or that its circuit fixes, does nothing. So routes, locks and the sequencer move the
same value in every model, and changing the model keeps the places.

`thr ratio knee range` · `atk rel tmode hold look` · `det schpf sce link stmode` · `voice drive` · `makeup automu mix` · `s2thr s2atk s2rel` (the limiter of the two DIODE
models).

On the panel a tap on a model also sets its values to where that model starts, and two quick taps on a knob give that model's
start back, not the cell's default. A route or the sequencer changes `mode` alone.

## Delay

| | Samples at 48 kHz |
|---|---|
| QUALITY ECO, STD, HQ | 0, 4, 61 (no, 2 times and 4 times oversampling) |
| LOOKAHEAD (CLEAN, BRICKWALL) | over 0: 240 (5 ms). Over 5 ms: 960 (20 ms) |

The plain sound in MIX is delayed with it. The mixer does not make up for it between tracks. An engine for each of the nine is made when the cell
starts; a change goes to one that has run along unheard until its delay is filled, so there is neither a click nor a gap.

## Cost

On the brain's Pi 4, of one core, at 128 samples, STD: 2 to 4 % for most models, 5 % OPTO 3A, 6 % OPTO 2A, 7 % MU 67. ECO is about a fifth less, HQ 2 % more.
