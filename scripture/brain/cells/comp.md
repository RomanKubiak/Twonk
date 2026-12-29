# comp: the COMP insert

[![Listen: COMP, Pumping](../../manual/sounds/fx-comp.avif)](../../manual/sounds/fx-comp.webm)

The COMP insert type runs through this cell (see [cells.md](../cells.md)): a feed-forward
compressor, stereo-linked, with peak detection, a hard knee and attack and release smoothed in
dB, built to go as far as limiting and crushing. Until 2026-12-14 it ran inside the core
(`fx::Slot`). The channel strips' compressor still does: the cell and the strip build the same
source. As a cell it gained a sidechain.

| Part | Where |
|---|---|
| The cell: values, texts, meters, the sidechain | [brain/src/MIXER/COMP/main.cpp](../../../brain/src/MIXER/COMP/main.cpp) |
| The compressor: `fx::Compressor`, shared with the channel strip | [brain/src/MIXER/COMP/Compressor.hpp](../../../brain/src/MIXER/COMP/Compressor.hpp), [brain/src/MIXER/COMP/Compressor.cpp](../../../brain/src/MIXER/COMP/Compressor.cpp) |
| Tests | [test_inserts_cell.cpp](../../../brain/test/test_inserts_cell.cpp) (the cell against the compressor, EXTERNAL), [test_effects.cpp](../../../brain/test/test_effects.cpp) (the strip's, the key) |

It describes itself as `compressor`, with four channels in (the slot's pair, then the sidechain:
[cells.md](../cells.md), The sidechain) and a pair out. It has a rack strip and a full view
([panel.lua](../../../brain/src/MIXER/COMP/panel.lua), [the rack strips](../cells.md#the-rack-strips)).
Both draw its curve with the level on it, and the gain taken away over the last seconds. The sidechain is patched on MIX > ROUTING ([routing.md](../routing.md)).

## Values

| Value | Group | What it does |
|---|---|---|
| THRESH | DETECTOR | -60 .. 0 dB |
| RATIO | DETECTOR | 1:1 up to infinity at the top |
| ATTACK | DETECTOR | Instant at 0, then 0.1 ms .. 100 ms |
| RELEASE | DETECTOR | 5 ms .. 2 s |
| SIDECHAIN | DETECTOR | INTERNAL: the detector hears the signal. EXTERNAL: it hears the track patched to it on ROUTING (silence with none, so nothing is compressed) |
| MAKEUP | OUT | 0 .. +40 dB |
| MIX | OUT | The compressed share, for parallel compression |

## Meters

`in` and `out`: the peaks of both channels since the core last took them. `reduction`: the gain
the compressor applied, at its lowest since the core last took it (a `gain` meter: 1 is none).

## Sessions from before the cell

A session saved with the old COMP insert brings the insert type back, as the cell with its
defaults: the old slot's values are not carried over. The channel strips' compressor values are
kept.
