# plate: the REVERB insert

[![Listen: REVERB, Cathedral](../../manual/sounds/fx-plate.avif)](../../manual/sounds/fx-plate.webm)

The REVERB insert type runs through this cell (see [cells.md](../cells.md)): a plate reverb after
Jon Dattorro, "Effect Design, Part 1" (JAES, 1997). It uses the published figure-of-eight tank: a
band-limited input through four diffusing allpasses, into two cross-coupled halves, read from seven
taps a side. The paper's lengths are for 29761 Hz and are scaled to the running rate. Until
2026-12-14 it ran inside the core (`fx::Slot`); the tank moved into the cell unchanged.

| Part | Where |
|---|---|
| The cell: values, texts, meters | [brain/src/MIXER/PLATE/main.cpp](../../../brain/src/MIXER/PLATE/main.cpp) |
| The tank: `plate::Plate` | [brain/src/MIXER/PLATE/Plate.hpp](../../../brain/src/MIXER/PLATE/Plate.hpp), [Plate.cpp](../../../brain/src/MIXER/PLATE/Plate.cpp) |
| Tests | [test_effects.cpp](../../../brain/test/test_effects.cpp) (the tank rings and dies away, DECAY, MIX), [test_inserts_cell.cpp](../../../brain/test/test_inserts_cell.cpp) (the cell against the tank) |

It describes itself as `reverb`, a stereo pair in and out, and has a rack strip and a full view
([panel.lua](../../../brain/src/MIXER/PLATE/panel.lua), [the rack strips](../cells.md#the-rack-strips)).
Both draw the tail as the values shape it.

## Values

| Value | Group | What it does |
|---|---|---|
| DECAY | TANK | The tank's feedback, 0.2 .. 0.98 |
| DAMP | TANK | The damping low-pass in the tank (and the input's bandwidth with it) |
| SIZE | TANK | Shortens the tank: the same structure, a smaller room (40 .. 100 %) |
| MOD | TANK | The modulated allpasses' swing, up to 16 samples at the paper's rate, at 1 Hz |
| PREDELAY | IN | 0 .. 100 ms |
| MIX | OUT | The wet share |

## Meters

`in` and `out`: the peaks of both channels since the core last took them.

## Sessions from before the cell

A session saved with the old REVERB brings the insert type back, as the cell with its defaults:
the old slot's values are not carried over.
