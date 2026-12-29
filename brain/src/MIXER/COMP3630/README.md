# comp3630/ — the Alesis 3630, lemus's circuit, as a cell

This cell is **AGPL-3.0** (`upstream/LICENSE`), and so is [bbe362](../BBE362/), which comes from the same
project. Read this before moving any of either anywhere else.

## Where it comes from

[lemus](https://github.com/lemus-dev/lemus) emulates studio gear part by part from the service manuals.
`upstream/a3630/core` is its 3630 and `../bbe362/upstream/bbe362/core` its BBE 362, both without the
plugin round them; `upstream/VERSION.txt` names the commit and the one line changed. Neither needs a ROM.
`main.cpp`, `panel.lua` and `presets.txt` are Twonk's, under the same licence as they are part of the same
program. The makers' names say what is emulated; the lettering on the panels is Twonk's own.

## What was left out

The plugin, its photo-like panel and the rear view. Its two rear switches a channel (LEVEL, SIDE CHAIN)
are one for both here. The hiss is there while sound plays, and fades when the unit rests.

## Why it is a cell, and why that matters

As `src/DRUMS/GEONKICK/README.md` explains: a cell is a process of its own that the core talks to through a
general contract, so the AGPL covers this folder and the program built from it, not the core. Nothing
here may be linked into the twonk target; to ship a Twonk without it, leave its name out of the `foreach`
in `CMakeLists.txt`, and its slot stays in the list and plays dry.
