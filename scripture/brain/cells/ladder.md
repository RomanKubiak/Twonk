# ladder: the LADDER insert

The LADDER insert type runs through this cell (see [cells.md](../cells.md)): the ladder filter of
JUCE 8 (`juce::dsp::LadderFilter`) ported without the framework, with a feedback loop round it
(the output back to the input, a 10 Hz DC blocker in the loop so it cannot lock up) and a dry/wet
mix. Until 2026-12-14 it ran inside the core (`fx::Slot`); the filter and the loop moved into the
cell unchanged.

| Part | Where |
|---|---|
| The cell: values, texts, meters, the feedback loop | [brain/cells/ladder/main.cpp](../../../brain/cells/ladder/main.cpp) |
| The filter: `ladder::LadderFilter` | [brain/cells/ladder/LadderFilter.hpp](../../../brain/cells/ladder/LadderFilter.hpp), [LadderFilter.cpp](../../../brain/cells/ladder/LadderFilter.cpp) |
| Tests | [test_inserts_cell.cpp](../../../brain/test/test_inserts_cell.cpp) (the cell against the filter) |

It describes itself as `filter`, a stereo pair in and out, and has no panel of its own: the core
makes one from its values, by group.

## Values

| Value | Group | What it does |
|---|---|---|
| MODE | FILTER | LP12, LP24 (the default), HP12, HP24, BP12, BP24; a change clears the filter, as JUCE's does |
| CUTOFF | FILTER | 20 Hz .. 20 kHz on a log scale (at most 0.45 of the rate) |
| RESO | FILTER | Resonance |
| DRIVE | DRIVE | The filter's drive, 1 .. 10 |
| FEEDBACK | DRIVE | Output fed back to the input, up to 1.2 |
| MIX | OUT | The wet share |

The filter smooths CUTOFF and RESO over 50 ms, so a value moved by the core's modulation (one
value a block, [cells.md](../cells.md), Modulation) glides rather than steps. A mono block (both
channels the same, as every drum voice is) runs the filter once.

## Meters

`in` and `out`: the peaks of both channels since the core last took them.

## Sessions from before the cell

A session saved with the old LADDER brings the insert type back, as the cell with its defaults:
the old slot's values are not carried over.
