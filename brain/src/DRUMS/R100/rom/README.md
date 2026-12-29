# The ROM the r100 cell needs

The Kawai R-100's sample ROM:

| File | Chip | Bytes | CRC-32 | SHA-1 |
|---|---|---|---|---|
| `r100_u24.bin` | U24, all 24 sounds | 524288 | `aaf1805e` | `5894b4cb03e17a5aa8c2b0c9b1b3d9285009a1c3` |

It is not in the repository. Without it, or with another, the cell is left out of the build with a warning.
The unit's program ROM is not needed: Twonk's steps play the sound board directly. See [ROMS.md](../../../../ROMS.md).
