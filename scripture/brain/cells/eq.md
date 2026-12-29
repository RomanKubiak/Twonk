# eq: the EQ insert

[![Listen: EQ, Small Speaker](../../manual/sounds/fx-eq.avif)](../../manual/sounds/fx-eq.webm)

The EQ insert type runs through this cell (see [cells.md](../cells.md)): a console EQ of five
biquad sections (RBJ cookbook) - low cut, low shelf, mid bell, high shelf, high cut - each off,
and costing nothing, while it is flat or out of the way. Until 2026-12-14 it ran inside the core
(`fx::Slot`). The channel strips' EQ still does: the cell and the strip build the same source.

| Part | Where |
|---|---|
| The cell: values, texts, meters | [brain/src/MIXER/EQ/main.cpp](../../../brain/src/MIXER/EQ/main.cpp) |
| The EQ: `fx::Equalizer`, shared with the channel strip | [brain/src/MIXER/EQ/Equalizer.hpp](../../../brain/src/MIXER/EQ/Equalizer.hpp), [brain/src/MIXER/EQ/Equalizer.cpp](../../../brain/src/MIXER/EQ/Equalizer.cpp) |
| Tests | [test_inserts_cell.cpp](../../../brain/test/test_inserts_cell.cpp) (the cell against the EQ), [test_effects.cpp](../../../brain/test/test_effects.cpp) (the strip's) |

It describes itself as `eq`, a stereo pair in and out, and has a rack strip and a full view
([panel.lua](../../../brain/src/MIXER/EQ/panel.lua), [the rack strips](../cells.md#the-rack-strips)).
Both draw what its filters do, 20 Hz to 20 kHz, a mark at each band.

## Values

| Value | Group | What it does |
|---|---|---|
| LOW | BANDS | A shelf at 120 Hz, ±15 dB (flat at half way) |
| MID | BANDS | A bell (Q 0.9), ±15 dB |
| MID FREQ | BANDS | The bell's frequency, 100 Hz .. 10 kHz |
| HIGH | BANDS | A shelf at 8 kHz, ±15 dB |
| LOW CUT | CUTS | A 12 dB/oct high-pass, 20 Hz .. 1 kHz; OFF at 0 |
| HIGH CUT | CUTS | A 12 dB/oct low-pass, 1 .. 20 kHz; OFF at the top |

The defaults are flat with both cuts off.

## Meters

`in` and `out`: the peaks of both channels since the core last took them.

## Sessions from before the cell

A session saved with the old EQ insert brings the insert type back, as the cell with its
defaults: the old slot's values are not carried over. The channel strips' EQ values are kept.
