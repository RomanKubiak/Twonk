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
| [tr707](tr707/rom/README.md) | `brain/cells/tr707/rom/tr707_ic34.bin` | 32768 | `fd2bfe67d4d03d2b2134aa7feebe9167c44b1f8d` | Roland TR-707, voices |
| | `brain/cells/tr707/rom/tr707_ic35.bin` | 32768 | `5cc866f345906d817147ae2a61bc36d7be926511` | Roland TR-707, voices |
| | `brain/cells/tr707/rom/tr707_ic19.bin` | 32768 | `965e23ad71e1f95d56307fa67272725dff46ba67` | Roland TR-707, crash cymbal |
| | `brain/cells/tr707/rom/tr707_ic22.bin` | 32768 | `6c7c0f002ed66e4ccf182a4538d9bb239623ac43` | Roland TR-707, ride cymbal |
| [hr16b](hr16b/rom/README.md) | `brain/cells/hr16b/rom/hr16b_u16.bin` | 524288 | `2f57fdd02f9b2146a551370a74cab1fa800145ab` | Alesis HR-16:B, samples |
| | `brain/cells/hr16b/rom/hr16b_u15.bin` | 524288 | `46b32a3ab2fbad67fb4566f607f578a2e9defd63` | Alesis HR-16:B, samples |
| [r100](r100/rom/README.md) | `brain/cells/r100/rom/r100_u24.bin` | 524288 | `5894b4cb03e17a5aa8c2b0c9b1b3d9285009a1c3` | Kawai R-100, samples |
| [ry30](ry30/rom/README.md) | `brain/cells/ry30/rom/ry30_prog.bin` | 131072 | `b7e00547c73b626ba2b775168cacc80ec2b5933b` | Yamaha RY30, program v1.10 (run at build time only) |
| | `brain/cells/ry30/rom/ry30_xj293a0.bin` | 1048576 | `896fe53da12590f3f0bbd002f85721bc2c820f8f` | Yamaha RY30, waves |
| | `brain/cells/ry30/rom/ry30_xj294b0.bin` | 1048576 | `54610aabb4b8ad1ccc826665034e7d98671ea1ee` | Yamaha RY30, waves |
| [korgm1](korgm1/rom/README.md) | `brain/cells/korgm1/rom/m1_ic32.bin` | 65536 | `2b96e054a08bf1091310d9367e35fbcf52003a80` | Korg M1, OS rev. 19, even bytes (IC32, 880319) |
| | `brain/cells/korgm1/rom/m1_ic23.bin` | 65536 | `8df016ae172904eb94bc782a054bd783878c6f75` | Korg M1, OS rev. 19, odd bytes (IC23, 880219) |
| | `brain/cells/korgm1/rom/m1_ic30.bin` | 65536 | `4759e8918961f080f2607d8213a789c7a81228d0` | Korg M1, tables (IC30) |
| | `brain/cells/korgm1/rom/m1_ic36.bin` | 524288 | `964fd245e46b4adf63b9b03b0490117b6df5e272` | Korg M1, waves (IC36) |
| | `brain/cells/korgm1/rom/m1_ic37.bin` | 524288 | `aa339c0972662d38773cdb533ceb0feb30b62eda` | Korg M1, waves (IC37) |
| | `brain/cells/korgm1/rom/m1_ic38.bin` | 524288 | `d2ecd6e7a8fdf6b52fc083628b92233a13db8198` | Korg M1, waves (IC38) |
| | `brain/cells/korgm1/rom/m1_ic39.bin` | 524288 | `6cbbd8421f777f3d39644474daac2b15f9636810` | Korg M1, waves (IC39) |
| | `brain/cells/korgm1/rom/m1_ic40.bin` | 524288 | `aa5a99ac697d673cf758eae323cbaeca0bb6f243` | Korg M1, waves (IC40) |
| | `brain/cells/korgm1/rom/m1_ic41.bin` | 524288 | `6952b5b8c2a72c3a515444f1d1841dc27fadd62a` | Korg M1, waves (IC41) |
| | `brain/cells/korgm1/rom/m1_ic42.bin` | 524288 | `9bda08cf5bddb733f203ed2f6622f18d9635d575` | Korg M1, waves (IC42) |
| | `brain/cells/korgm1/rom/m1_ic43.bin` | 524288 | `bf87f16fa6af1a3076c19c12901b02cbefac3fce` | Korg M1, waves (IC43) |
| | `brain/cells/korgm1/rom/M1preld.syx` | 49791 | `e806bfdd9f4e6e29101414ef74a15172a32fd06c` | Korg M1, the factory sounds, Korg's own SysEx file |
| [virusc](virusc/rom/README.md) | `brain/cells/virusc/rom/virus_c.bin` | 524288 | `4c34546889d90522a8d85300c471f18339f88f72` | Access Virus C, OS 6.6 and its 768 programs |

The jd990 also has wave ROMs, without which it builds but is silent: `jd990_wa.bin`, `jd990_wb.bin` and
`jd990_wc.bin`, or in their place the JD-800's three. Their sizes and sums are in its
[README](jd990/rom/README.md).

The ROM becomes part of the cell's program (`.incbin`), so the brain needs no file beside it, and a built
`cells/<name>` is as little to be given away as the ROM itself.

For a new cell with a ROM: put it in `cells/<name>/rom/`, write that folder's README.md and a row here, and
build the cell behind `twonk_rom()` in [CMakeLists.txt](../CMakeLists.txt), which checks the SHA-1.
