# OPENFILTER: a dynamic equalizer of sixteen bands, as a cell

This cell is **AGPL-3.0-or-later** (`upstream/LICENSE`). It is a program of its own, and nothing of it goes into the `twonk` program.

## Where it comes from

[OpenFilter](https://github.com/asantamarian/openfilter), version 0.1.2, commit ca74aad. `upstream/dsp` is its engine, which needs nothing but the
standard library. Two things are changed in it. The left and the right filter of a band run in one loop, both halves of one register
(`ChannelFilter::processPair`), which takes 40 % off their time on the brain; what comes out is the same to the last bit. And the thread that
works out LINEAR's kernels rests while there are none to make. `upstream/VERSION.txt` names the places.

`main.cpp`, `Picture.hpp`, `panel.lua`, `presets.py` (which writes `presets.txt`) are Twonk's, under the same licence.

More: [scripture/brain/cells/openfilter.md](../../../../scripture/brain/cells/openfilter.md).
