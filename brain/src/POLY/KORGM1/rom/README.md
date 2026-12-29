# The files the korgm1 cell needs

None of them is in the repository. See [ROMS.md](../../../../ROMS.md).

**To compile**, all twelve:

| File | Bytes | SHA-1 | What it is |
|---|---|---|---|
| `m1_ic32.bin` | 65536 | `2b96e054a08bf1091310d9367e35fbcf52003a80` | OS rev. 19, even bytes (IC32, 880319) |
| `m1_ic23.bin` | 65536 | `8df016ae172904eb94bc782a054bd783878c6f75` | OS rev. 19, odd bytes (IC23, 880219) |
| `m1_ic30.bin` | 65536 | `4759e8918961f080f2607d8213a789c7a81228d0` | tables (IC30) |
| `m1_ic36.bin` | 524288 | `964fd245e46b4adf63b9b03b0490117b6df5e272` | waves (IC36) |
| `m1_ic37.bin` | 524288 | `aa339c0972662d38773cdb533ceb0feb30b62eda` | waves (IC37) |
| `m1_ic38.bin` | 524288 | `d2ecd6e7a8fdf6b52fc083628b92233a13db8198` | waves (IC38) |
| `m1_ic39.bin` | 524288 | `6cbbd8421f777f3d39644474daac2b15f9636810` | waves (IC39) |
| `m1_ic40.bin` | 524288 | `aa5a99ac697d673cf758eae323cbaeca0bb6f243` | waves (IC40) |
| `m1_ic41.bin` | 524288 | `6952b5b8c2a72c3a515444f1d1841dc27fadd62a` | waves (IC41) |
| `m1_ic42.bin` | 524288 | `9bda08cf5bddb733f203ed2f6622f18d9635d575` | waves (IC42) |
| `m1_ic43.bin` | 524288 | `bf87f16fa6af1a3076c19c12901b02cbefac3fce` | waves (IC43) |
| `M1preld.syx` | 49791 | `e806bfdd9f4e6e29101414ef74a15172a32fd06c` | the factory sounds, Korg's own SysEx file |

Without one of them, or with another version, the cell is left out of the build with a warning.

The first eleven are the instrument's chips; the dumps are found named after them, `rev19-IC32-880319.bin`,
`IC30.bin`, `IC36.bin` and so on. `M1preld.syx` is what Korg gives away to load the factory sounds back into an M1
(M1 PreLoad Data, on its support pages, under its licence). The build has the OS take it in as the instrument did,
over MIDI, and keeps what the battery memory then holds.
