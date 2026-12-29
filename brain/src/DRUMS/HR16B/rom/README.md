# The ROMs the hr16b cell needs

The Alesis HR-16:B's two sample ROMs, 524288 bytes each:

| File | Chip | SHA-1 |
|---|---|---|
| `hr16b_u16.bin` | U16, the first half | `2f57fdd02f9b2146a551370a74cab1fa800145ab` |
| `hr16b_u15.bin` | U15, the second half | `46b32a3ab2fbad67fb4566f607f578a2e9defd63` |

They are not in the repository. Without both, or with others (the HR-16's are other sounds), the cell is left
out of the build with a warning. The unit's program ROM is not needed: Twonk's steps play the sound board
directly. See [ROMS.md](../../../../ROMS.md).
