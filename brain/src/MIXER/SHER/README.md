# sher/ — SHER, a dual filterbank, as a cell

`upstream/` is under the **PolyForm Noncommercial License 1.0.0** (`upstream/LICENSE`).

> Required Notice: Copyright 2026 L'Cronx

**This is not an open source licence.** Using it, changing it and passing it on are allowed for
noncommercial purposes only, with the licence and the notice above kept. A Twonk that is sold, or used
to make money, must not contain this cell unless its author allows it. To leave it out: take the
`twonk_cell(sher ...)` lines from `brain/CMakeLists.txt` (the SHER insert then passes the sound
through) or delete `cells/sher` from an installed brain.

As with the GPL cells (`src/DRUMS/GEONKICK/README.md`), the cell is a process of its own, and **nothing in
this folder may be added to the `twonk` target.**

## Where it comes from

[SHER](https://github.com/sunskiefer/SHER) 0.1.4, commit `9c4e1897e5bc63dc27b00feb824fd5a8c6ec1cd3`
(2026-12-12), a plugin for the MPC after the Sherman Filterbank 2. `upstream/` holds its engine, its
tables, the list of its settings and its 96 presets, unchanged.

| Here | What |
|---|---|
| `upstream/` | upstream's, as it came |
| `main.cpp` | the cell round the engine (Twonk's) |
| `panel.lua` | the panel, laid out after the hardware's face (Twonk's; none of upstream's pictures) |
| `presets.lua` | upstream's presets with the cell's values, made by `brain/tools/sher_presets.py`: run it again after a change of `upstream/` |

## What differs from upstream

- **Inputs.** Upstream takes the sound on its left input and a sidechain on its right. Here SOURCE MONO
  sums the track's two channels into the first and gives the second to the slot's SC TRACK; SOURCE
  STEREO is upstream's stereo, which has no sidechain.
- **Switches** read ON as 1; in upstream's numbering it is 0.
- **Left out**, as the engine does nothing with them: the ranges of A, D and R, CONT TIMES, VOICING, the
  buses of FM and AM. ECO is QUALITY LOW.
- **HIT** is a trigger note for both envelopes, held as long as the button is. A trigger note let go
  begins the release; in upstream an envelope that only a note had opened stays open.
- Three presets do not do what they are called in upstream either, and are carried over as they are:
  STEREO TRUE is not stereo, and FM SIDECHAIN R and AM SIDECHAIN R do not listen to the sidechain. Turn
  SOURCE, FM FROM or AM FROM by hand.
