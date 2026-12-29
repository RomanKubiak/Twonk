# The file the virusc cell needs

It is not in the repository. See [ROMS.md](../../../../ROMS.md).

**To compile:**

| File | Bytes | SHA-1 | What it is |
|---|---|---|---|
| `virus_c.bin` | 524288 | `4c34546889d90522a8d85300c471f18339f88f72` | Access Virus C, OS 6.6: its flash (an AM29F040B), the firmware and the 768 programs of banks C to H |

Without it, or with another version, the cell is left out of the build with a warning.

A dump of that chip is found as `Access Virus C (am29f040b_6v6)`.
