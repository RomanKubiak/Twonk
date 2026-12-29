# drive: the DRIVE insert

[![Listen: DRIVE, Muff Wall on a guitar](../../manual/sounds/fx-drive.avif)](../../manual/sounds/fx-drive.webm)

The DRIVE insert type runs through this cell (see [cells.md](../cells.md)): the odyssey board's
drive models, built from the firmware's own source so the insert and the board's per-voice drive
are one implementation, and the Tone Bender MkII the Pro-One uses. One shaper runs per channel,
as the board runs one per voice. Until 2026-12-14 it ran inside the core (`fx::Slot`); it moved
into the cell unchanged.

| Part | Where |
|---|---|
| The cell: values, texts, meters | [brain/src/MIXER/DRIVE/main.cpp](../../../brain/src/MIXER/DRIVE/main.cpp) |
| The board's models: `odyssey::Drive` | [limbs/odyssey/include/Drive.hpp](../../../limbs/odyssey/include/Drive.hpp), [limbs/odyssey/src/Drive.cpp](../../../limbs/odyssey/src/Drive.cpp) |
| The Tone Bender, its gate and cuts: `ToneBender` | [brain/src/MIXER/DRIVE/ToneBender.hpp](../../../brain/src/MIXER/DRIVE/ToneBender.hpp), [brain/src/MIXER/DRIVE/ToneBender.cpp](../../../brain/src/MIXER/DRIVE/ToneBender.cpp) |
| Tests | [test_inserts_cell.cpp](../../../brain/test/test_inserts_cell.cpp) (the cell against the board's RAT, every model bounded and not a bypass) |

It describes itself as `distortion`, a stereo pair in and out, and has a rack strip and a full view
([panel.lua](../../../brain/src/MIXER/DRIVE/panel.lua), [the rack strips](../cells.md#the-rack-strips)).
Both draw what the chosen model does to a sine.

## Values

| Value | Group | What it does |
|---|---|---|
| MODEL | PEDAL | CLIP, DIODE, GERM, RAT (the default), MUFF, FOLD - the board's, in its order - and TBEND, the Tone Bender |
| DRIVE, TONE, LEVEL | PEDAL | Into the shaper, its tone, and the output level (TBEND: its attack, bias and level) |
| GATE | FRAME | The Tone Bender's gate, round every model; OFF at 0 |
| LO CUT, HI CUT | FRAME | Its cuts before and after the shaper, round every model; OFF at 0 |
| MIX | OUT | The wet share |

A mono block (both channels the same, as every drum voice is) is shaped once, and the right
channel copies the left.

## Meters

`in` and `out`: the peaks of both channels since the core last took them.

## Sessions from before the cell

A session saved with the old DRIVE brings the insert type back, as the cell with its defaults: the
old slot's values are not carried over. The `drivemodels` line that older files carry (from when
TBEND joined the models) is read and ignored.
