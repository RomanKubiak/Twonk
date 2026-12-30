# FCOMP: FCompressor's fourteen compressors, as a cell

This cell is **GPL-3.0** (`upstream/LICENSE`). It is a program of its own, and nothing of it goes into the `twonk` program.

## Where it comes from

[FCompressor](https://github.com/Snipet/FCompressor) by Sean Funk. `upstream/fcdsp` is its sound library and `upstream/factory` its factory
presets, both unchanged; `upstream/VERSION.txt` names the commit. The plugin, its editor and JUCE are left out. The models' names
describe kinds of circuits.

`main.cpp`, `Model.hpp`, `tables.cpp`, `panel.lua` are Twonk's, under the same licence. `models.lua` and `presets.txt` are **written by
`tables.cpp`** from upstream's tables. To take a newer FCompressor:

    cp -r .../Source/fcdsp upstream/ && cp .../Source/plugin/factory/*.inc upstream/factory/
    make -C ../../../test fcomp_tables && ../../../test/fcomp_tables     # in this folder: writes both
    make -C ../../../test run-test_fcomp

and put the new commit into `upstream/VERSION.txt`.

## The compiler

Upstream builds with Clang only; Twonk with GCC. Commit 2ea30db was built with GCC 16 on a PC and its own sound tests run against
upstream's reference numbers: all 210 passed. The flags are upstream's (never `-ffast-math`); a PC needs AVX2 and FMA, ARM has NEON.

More: [scripture/brain/cells/fcomp.md](../../../../scripture/brain/cells/fcomp.md).
