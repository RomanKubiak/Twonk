# tube2k2m: the 2K2M insert

[![Listen: 2K2M, Drum Bus Grit](../../manual/sounds/fx-tube2k2m.avif)](../../manual/sounds/fx-tube2k2m.webm)

The 2K2M insert type runs through this cell (see [cells.md](../cells.md)): the 2K2M drum
compressor (`../../2k2m`, rev 2: a variable-mu compressor on the Soviet 2K2M pentode, V1 a
push-pull pair, the sidechain from its output) as a circuit simulation. Until 2026-12-14 it ran
inside the core (`fx::Slot`); the simulation moved into the cell unchanged. It is the first cell
that takes a **sidechain** (ABI 9): its inputs 2-3 carry the track patched to it on MIX > ROUTING ([routing.md](../routing.md)).

| Part | Where |
|---|---|
| The cell: values, texts, meters | [brain/src/MIXER/TUBE2K2M/main.cpp](../../../brain/src/MIXER/TUBE2K2M/main.cpp) |
| The circuit: `k2m::Unit`, `k2m::Circuit` (rev 1, rev 2) | [brain/src/MIXER/TUBE2K2M/Tube2k2m.hpp](../../../brain/src/MIXER/TUBE2K2M/Tube2k2m.hpp), [Tube2k2m.cpp](../../../brain/src/MIXER/TUBE2K2M/Tube2k2m.cpp) |
| Tests | [test_2k2m.cpp](../../../brain/test/test_2k2m.cpp) (the circuit on the bench), [test_2k2m_cell.cpp](../../../brain/test/test_2k2m_cell.cpp) (the cell against the circuit, INTERNAL and EXTERNAL), the 2K2M block of [test_cellrack.cpp](../../../brain/test/test_cellrack.cpp) (SC TRACK through a slot) |

It describes itself as `compressor`, four channels in (two pairs: the slot's, the sidechain's)
and two out. It has a rack strip and a full view
([panel.lua](../../../brain/src/MIXER/TUBE2K2M/panel.lua), [the rack strips](../cells.md#the-rack-strips)).
The full view is the unit's own front in neon; the strip has its meter, its five tubes and every value
but the switches of the front.

## Values

| Value | Group | What it does |
|---|---|---|
| INPUT | GAIN CELL | The track into T1, -24 .. +12 dB (0 dB: 1.0 is 1 V peak at V1's grid) |
| BIAS | GAIN CELL | RV_BIAS: V1's idle bias, 0 .. -2.6 V |
| THRESH | DETECTOR | RV_THR (linear on rev 2) |
| ATTACK | DETECTOR | RV_ATT and R_ATT into C_t, about 3 .. 53 ms |
| RELEASE | DETECTOR | RV_REL (log) and R_REL from C_t, about 50 ms .. 1 s |
| SC HPF | DETECTOR | SW3: the sidechain's high-pass, 90 Hz or 270 Hz |
| SIDECHAIN | DETECTOR | SW1: INTERNAL (the unit's own output, feedback) or EXTERNAL (the slot's sidechain) |
| DRIVE | OUTPUT STAGE | RV_DRV into V2 |
| SCREEN | OUTPUT STAGE | SW2: V2's screen at 75 V (CLEAN) or 47 V (CRUNCH) |
| MIX, OUTPUT | OUT | Not on the board: the circuit against the dry track, and -24 .. +12 dB after it |

## The sidechain

The core gives every slot whose cell takes a sidechain (`Descriptor::channelsIn` 4) one more
value of its own, **SC TRACK**: OFF, then every mixer track by name (`<slot>.tb.sc.track`, kept
in the session like the cell's). It is patched on MIX > ROUTING. Each block the core reads that track's signal before its fader
(`fx::sidechainOf`, the mixer's tap) and copies it, mono, into the cell's inputs 2 and 3; with
OFF they are silence. The 2K2M's detector hears it with SIDECHAIN on EXTERNAL; on INTERNAL the
sidechain is not used.

## Meters

`in` and `out` (the peaks of both channels since the core last took them) and `reduction`, a
gain meter: the most gain V1 took off in that time, from its slope (1 is none). It replaces the
reduction bar the mixer drew under the old insert.

## Sessions from before the cell

A session saved with the old 2K2M brings the insert type back, as the cell with its defaults:
the old slot's values (and its SC TRACK, the slot's twelfth value) are not carried over.
