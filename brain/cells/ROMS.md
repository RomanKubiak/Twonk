# ROMs the cells need

Some cells run a real machine's own firmware. The ROMs are not ours to give away: they are ignored by git
(`brain/cells/*/rom/*`), and this file and the README in each `rom/` folder say what has to be there. A
cell whose ROM is missing, or is another version, is left out of the build with a warning that names the
file; everything else builds, and its tests are skipped. Put the file there and build again: nothing else
to do.

| Cell | File in the source tree | Bytes | SHA-1 | What it is |
|---|---|---|---|---|
| [quadraverb](quadraverb/rom/README.md) | `brain/cells/quadraverb/rom/qvv203.bin` | 65536 | `5f97c5cb6b209643bed6ec4046662c87c317a9ee` | Alesis QuadraVerb Plus, firmware v2.03 |
| [jd990](jd990/rom/README.md) | `brain/cells/jd990/rom/jd990_v105.bin` | 524288 | `9e74c6e8b22b26e4427830487ca5074bdd2bd352` | Roland JD-990, firmware v1.05 |

The jd990 also has wave ROMs, without which it builds but is silent: `jd990_wa.bin`, `jd990_wb.bin` and
`jd990_wc.bin`, or in their place the JD-800's three. Their sizes and sums are in its
[README](jd990/rom/README.md).

The ROM becomes part of the cell's program (`.incbin`), so the brain needs no file beside it, and a built
`cells/<name>` is as little to be given away as the ROM itself.

For a new cell with a ROM: put it in `cells/<name>/rom/`, write that folder's README.md and a row here, and
build the cell behind `twonk_rom()` in [CMakeLists.txt](../CMakeLists.txt), which checks the SHA-1.
