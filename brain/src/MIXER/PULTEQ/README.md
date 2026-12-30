# PULTEQ: the Pultec EQP-1A, as a cell

This cell is **GPL-3.0** (`upstream/LICENSE`). It is a program of its own, and nothing of it goes into the `twonk` program.

## Where it comes from

[Pult-EQ](https://github.com/consint/Pult-EQ) by consint, commit 7d4f351, a plugin made with HISE. Its equalizer is a Faust program, the
example of Faust's [wdmodels](https://faustlibraries.grame.fr/libs/wdmodels/) library by Dirk Roosenburg: the unit's passive network, part
by part, as a wave digital filter. Its tube is [Airwindows' Tube2](https://github.com/airwindows/airwindows) (MIT). `upstream/` has those files
as they came, to compare with; they are not compiled.

`pultec.dsp` is the network with the changes named in its head, `Pultec.hpp` what Faust makes of it. After a change run `./faust.sh` (needs
Faust); the build itself does not need it. `Engine.hpp`, `main.cpp`, `panel.lua` and `presets.txt` are Twonk's, under the same licence.

More: [scripture/brain/cells/pulteq.md](../../../../scripture/brain/cells/pulteq.md).
