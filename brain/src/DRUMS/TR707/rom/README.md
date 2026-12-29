# The ROMs the tr707 cell needs

The Roland TR-707's four sample ROMs, 32768 bytes each:

| File | Chip | SHA-1 |
|---|---|---|
| `tr707_ic34.bin` | IC34, voices | `fd2bfe67d4d03d2b2134aa7feebe9167c44b1f8d` |
| `tr707_ic35.bin` | IC35, voices | `5cc866f345906d817147ae2a61bc36d7be926511` |
| `tr707_ic19.bin` | IC19, crash cymbal | `965e23ad71e1f95d56307fa67272725dff46ba67` |
| `tr707_ic22.bin` | IC22, ride cymbal | `6c7c0f002ed66e4ccf182a4538d9bb239623ac43` |

They are not in the repository. Without all four, or with others, the cell is left out of the build with a
warning. The unit's program ROM (IC13) is not needed: Twonk's steps trigger the sound board directly. See
[ROMS.md](../../../../ROMS.md).
