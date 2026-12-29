# lex224

Lexicon's 224 (firmware 4.4) and 224XL (8.21) digital reverberators as an insert: the units' 28 programs on
[Cineol-X](https://github.com/temaniak/cineolX)'s engine.

**Neither Cineol-X nor the emulator it uses ([Reflexion](https://github.com/joelanders/reflexion-224)) has a
licence**, so none of their code is in this repository: `upstream/` is a git submodule pointing at theirs. Get it with

    git submodule update --init brain/src/MIXER/LEX224/upstream
    git -C brain/src/MIXER/LEX224/upstream submodule update --init deps/reflexion

A built `cells/lex224` holds their code and Lexicon's data:
it is not to be given away.

**It needs the units' ROMs, which are not in the repository**: [rom/README.md](rom/README.md). Without the ROMs or the
submodule the cell is left out of the build with a warning, and its slot plays dry.

The rest is in [scripture/brain/cells/lex224.md](../../../../scripture/brain/cells/lex224.md).
