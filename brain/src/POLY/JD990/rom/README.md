# The ROMs the jd990 cell needs

None of them is in the repository. See [ROMS.md](../../../../ROMS.md).

**To compile**, one file, the JD-990's program ROM, firmware v1.05:

| File | Bytes | SHA-1 |
|---|---|---|
| `jd990_v105.bin` | 524288 | `9e74c6e8b22b26e4427830487ca5074bdd2bd352` |

Without it, or with another version, the cell is left out of the build with a warning.

**To sound**, the wave ROMs. The JD-990's own three hold all of its 195 waves:

| File | Bytes | MD5 |
|---|---|---|
| `jd990_wa.bin` | 2097152 | `f11ddecc8638b7c384170b79c58c035b` |
| `jd990_wb.bin` | 2097152 | `15f7111543fa9e5686a1e5cbd329d63e` |
| `jd990_wc.bin` | 2097152 | `68aba5ad943a52b00dcb1d3491a3bc0b` |

(Dumps are also found as `wa_r15209393.bin`, `wb_r15209394.bin` and `wc_r15209395.bin`, after the chips.) While they are not here, the JD-800's three do for the 108 waves the two machines share, and the panel
dims the rest:

| File | Bytes | SHA-1 |
|---|---|---|
| `roland_jd800_waverom1.bin` | 1048576 | `7ac9943f1769913d7bbf95c5cca76ca711179641` |
| `roland_jd800_waverom2.bin` | 1048576 | `5c364e3b9c1b206fe94fbaa190caa17b01189937` |
| `roland_jd800_waverom3.bin` | 1048576 | `2861baa9a6f42a1257c241927815ed366becd7dc` |

With neither set the cell builds, and is only its effects and its panel. Put the files here and build
again; the JD-990's are taken first.
