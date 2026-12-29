# vacmod: the VACMOD insert

[![Listen: VACMOD, Bell Ring on electric piano](../../manual/sounds/fx-vacmod.avif)](../../manual/sounds/fx-vacmod.webm)

The VACMOD insert type runs through this cell (see [cells.md](../cells.md)): the vacmod board
(the vacuum-tube ring modulator, `../vacmod`, gen_vacmod.py) as a circuit simulation, with its
Atari Punk Console. Until 2026-12-14 it ran inside the core (`fx::Slot`); the simulation moved
into the cell unchanged, and its routing changed: the insert's **stereo input** now carries both
signals the ring modulator multiplies.

| Part | Where |
|---|---|
| The cell: values, routing, MIDI, meters | [brain/src/MIXER/VACMOD/main.cpp](../../../brain/src/MIXER/VACMOD/main.cpp) |
| The board: `vacmod::Circuit` (tubes, the pair, Q1, the clipper, B+, the 556) | [brain/src/MIXER/VACMOD/VacMod.hpp](../../../brain/src/MIXER/VACMOD/VacMod.hpp), [VacMod.cpp](../../../brain/src/MIXER/VACMOD/VacMod.cpp) |
| Tests | [test_vacmod.cpp](../../../brain/test/test_vacmod.cpp) (the board), [test_vacmod_cell.cpp](../../../brain/test/test_vacmod_cell.cpp) (the cell against the board, and MIDI), the VACMOD block of [test_cellrack.cpp](../../../brain/test/test_cellrack.cpp) (MIDI from the hub to a slot) |

It describes itself as `ring modulator`, a stereo pair in and out, and takes notes, controllers
and pitch bend (`vacmod --describe`). It has a rack strip and a full view
([panel.lua](../../../brain/src/MIXER/VACMOD/panel.lua), [the rack strips](../cells.md#the-rack-strips)).
Both draw the modulator, the carrier and their product; MODULATOR, CARRIER and CLIP step on the strip
at a tap on their left or right half. The MIDI values are in the full view only.

## Routing: LEFT is the carrier

| Value | Choices | What it does |
|---|---|---|
| MODULATOR | **RIGHT IN**, APC, APC SYNC | What goes to the MOD jack: the input's right channel, or the APC (free, or hard-synced to the carrier's rising edges) |
| CARRIER | **LEFT IN**, SINE | What drives Q1, the pair's tail: the input's left channel, or the board's own sine (SINE FREQ) |

So a stereo source with the carrier on the left and the modulator on the right is the ring
modulator's two inputs; a track panned or a group, a bus, or the input pair can feed them. On a
mono track LEFT and RIGHT are the same signal: RIGHT IN then gives the signal times itself (a
squarer, octaves up), APC the signal times the oscillator. With CARRIER SINE the left channel is
not used. The board is mono: its output goes to both channels.

## The board's values

CLIP (J7: CLEAN, SILICON, SCHOTTKY: the diodes in the feedback loop), DRIVE (the level at the
MOD jack: 1 mV .. 1 V for full scale, or RV7 for the APC), SINE FREQ (20 Hz .. 5 kHz), CAR LEVEL
(RV1), BALANCE (RV2: the pair's balance, with a null where the carrier cancels), FEEDBACK (RV4),
OUTPUT (-24 .. +12 dB), and the APC's PITCH (RV5, the astable) and PULSE (RV6, the monostable: a
pulse longer than the period divides the pitch, the console's steps).

## MIDI: the APC played

Notes reach the cell on its own line, patched on MIX > ROUTING ([routing.md](../routing.md)), on any channel.
APC says whether it listens: PLAYED, or FREE, running at PITCH. Patching notes to it turns it to PLAYED.

- **Notes** set the APC's pitch (the last one held, as the board's astable rate), and with NOTES
  on GATE open it while held and close it when none is (smoothed, no click); on HOLD it keeps
  sounding at the last note's pitch (PITCH until the first note).
- **Pitch bend** moves that pitch by BEND (2 or 12 semitones each way).
- **The mod wheel** (CC 1) widens the pulse: from PULSE at 0 to the longest at 127, so it sweeps
  the APC through its divisions.
- All notes off (CC 120, 123) closes it.

Events land where they fall in the block: the cell runs the board in pieces between them.

## Meters

`in.left`, `in.right` and `out` (the peaks since the core last took them) and `apc` (1 while the
APC is the modulator and open).

## Sessions from before the cell

A session saved with the old VACMOD brings the insert type back, as the cell with its defaults:
the old slot's values (SOURCE, OTHER TRACK and the rest) are not carried over. The OTHER TRACK
modulator is gone; route that track to the right channel instead.
