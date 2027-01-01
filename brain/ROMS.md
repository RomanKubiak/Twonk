# ROMs the cells need

Some cells run a real machine's own firmware. The ROMs are not ours to give away: they are ignored by git
(`brain/src/*/*/rom/*`), and this file and the README in each `rom/` folder say what has to be there. A
cell whose ROM is missing, or is another version, is left out of the build with a warning that names the
file; everything else builds, and its tests are skipped. Put the file there and build again: nothing else
to do.

| Cell | File in the source tree | Bytes | SHA-1 | What it is |
|---|---|---|---|---|
| [quadraverb](src/MIXER/QUADRAVERB/rom/README.md) | `brain/src/MIXER/QUADRAVERB/rom/qvv203.bin` | 65536 | `5f97c5cb6b209643bed6ec4046662c87c317a9ee` | Alesis QuadraVerb Plus, firmware v2.03 |
| [jd990](src/POLY/JD990/rom/README.md) | `brain/src/POLY/JD990/rom/jd990_v105.bin` | 524288 | `9e74c6e8b22b26e4427830487ca5074bdd2bd352` | Roland JD-990, firmware v1.05 |
| [tr707](src/DRUMS/TR707/rom/README.md) | `brain/src/DRUMS/TR707/rom/tr707_ic34.bin` | 32768 | `fd2bfe67d4d03d2b2134aa7feebe9167c44b1f8d` | Roland TR-707, voices |
| | `brain/src/DRUMS/TR707/rom/tr707_ic35.bin` | 32768 | `5cc866f345906d817147ae2a61bc36d7be926511` | Roland TR-707, voices |
| | `brain/src/DRUMS/TR707/rom/tr707_ic19.bin` | 32768 | `965e23ad71e1f95d56307fa67272725dff46ba67` | Roland TR-707, crash cymbal |
| | `brain/src/DRUMS/TR707/rom/tr707_ic22.bin` | 32768 | `6c7c0f002ed66e4ccf182a4538d9bb239623ac43` | Roland TR-707, ride cymbal |
| [hr16b](src/DRUMS/HR16B/rom/README.md) | `brain/src/DRUMS/HR16B/rom/hr16b_u16.bin` | 524288 | `2f57fdd02f9b2146a551370a74cab1fa800145ab` | Alesis HR-16:B, samples |
| | `brain/src/DRUMS/HR16B/rom/hr16b_u15.bin` | 524288 | `46b32a3ab2fbad67fb4566f607f578a2e9defd63` | Alesis HR-16:B, samples |
| [r100](src/DRUMS/R100/rom/README.md) | `brain/src/DRUMS/R100/rom/r100_u24.bin` | 524288 | `5894b4cb03e17a5aa8c2b0c9b1b3d9285009a1c3` | Kawai R-100, samples |
| [ry30](src/DRUMS/RY30/rom/README.md) | `brain/src/DRUMS/RY30/rom/ry30_prog.bin` | 131072 | `b7e00547c73b626ba2b775168cacc80ec2b5933b` | Yamaha RY30, program v1.10 (run at build time only) |
| | `brain/src/DRUMS/RY30/rom/ry30_xj293a0.bin` | 1048576 | `896fe53da12590f3f0bbd002f85721bc2c820f8f` | Yamaha RY30, waves |
| | `brain/src/DRUMS/RY30/rom/ry30_xj294b0.bin` | 1048576 | `54610aabb4b8ad1ccc826665034e7d98671ea1ee` | Yamaha RY30, waves |
| [korgm1](src/POLY/KORGM1/rom/README.md) | `brain/src/POLY/KORGM1/rom/m1_ic32.bin` | 65536 | `2b96e054a08bf1091310d9367e35fbcf52003a80` | Korg M1, OS rev. 19, even bytes (IC32, 880319) |
| | `brain/src/POLY/KORGM1/rom/m1_ic23.bin` | 65536 | `8df016ae172904eb94bc782a054bd783878c6f75` | Korg M1, OS rev. 19, odd bytes (IC23, 880219) |
| | `brain/src/POLY/KORGM1/rom/m1_ic30.bin` | 65536 | `4759e8918961f080f2607d8213a789c7a81228d0` | Korg M1, tables (IC30) |
| | `brain/src/POLY/KORGM1/rom/m1_ic36.bin` | 524288 | `964fd245e46b4adf63b9b03b0490117b6df5e272` | Korg M1, waves (IC36) |
| | `brain/src/POLY/KORGM1/rom/m1_ic37.bin` | 524288 | `aa339c0972662d38773cdb533ceb0feb30b62eda` | Korg M1, waves (IC37) |
| | `brain/src/POLY/KORGM1/rom/m1_ic38.bin` | 524288 | `d2ecd6e7a8fdf6b52fc083628b92233a13db8198` | Korg M1, waves (IC38) |
| | `brain/src/POLY/KORGM1/rom/m1_ic39.bin` | 524288 | `6cbbd8421f777f3d39644474daac2b15f9636810` | Korg M1, waves (IC39) |
| | `brain/src/POLY/KORGM1/rom/m1_ic40.bin` | 524288 | `aa5a99ac697d673cf758eae323cbaeca0bb6f243` | Korg M1, waves (IC40) |
| | `brain/src/POLY/KORGM1/rom/m1_ic41.bin` | 524288 | `6952b5b8c2a72c3a515444f1d1841dc27fadd62a` | Korg M1, waves (IC41) |
| | `brain/src/POLY/KORGM1/rom/m1_ic42.bin` | 524288 | `9bda08cf5bddb733f203ed2f6622f18d9635d575` | Korg M1, waves (IC42) |
| | `brain/src/POLY/KORGM1/rom/m1_ic43.bin` | 524288 | `bf87f16fa6af1a3076c19c12901b02cbefac3fce` | Korg M1, waves (IC43) |
| | `brain/src/POLY/KORGM1/rom/M1preld.syx` | 49791 | `e806bfdd9f4e6e29101414ef74a15172a32fd06c` | Korg M1, the factory sounds, Korg's own SysEx file |
| [ppg](src/POLY/PPG/rom/README.md) | `brain/src/POLY/PPG/rom/w23_64.bin` | 8192 | `7654e261d070f85e5a3a81eb12886b9b182b98d4` | PPG Wave 2.3, software version 6, EPROM at 4000 |
|  | `brain/src/POLY/PPG/rom/w23_66.bin` | 8192 | `d11fdc9854dbbde770991319e27b31bdcbe91bbf` | PPG Wave 2.3, software version 6, EPROM at 6000 |
|  | `brain/src/POLY/PPG/rom/w23_68.bin` | 8192 | `b6ec8a4a239a857150e7e2a71f0d377c9483f2d9` | PPG Wave 2.3, software version 6, EPROM at 8000 |
|  | `brain/src/POLY/PPG/rom/w23_6a.bin` | 8192 | `1819a4d0d0f2cda004fbe1d3834543cc544dd64e` | PPG Wave 2.3, software version 6, EPROM at A000 |
|  | `brain/src/POLY/PPG/rom/w23_6c.bin` | 8192 | `97377515367c93cecfb19a198945b010872b0d59` | PPG Wave 2.3, software version 6, EPROM at C000 |
|  | `brain/src/POLY/PPG/rom/w23_6e0.bin` | 8192 | `09bbd10fdc6e9d593c687a97f546a36683aa947f` | PPG Wave 2.3, software version 6, EPROM at E000 |
|  | `brain/src/POLY/PPG/rom/w23fact.syx` | 10368 | `25cea6aa6d2b2446cc8ca1c4e341f0a911ac3de8` | PPG Wave 2.3, the 100 factory programs, a SysEx dump |
| [virusc](src/POLY/VIRUSC/rom/README.md) | `brain/src/POLY/VIRUSC/rom/virus_c.bin` | 524288 | `4c34546889d90522a8d85300c471f18339f88f72` | Access Virus C, OS 6.6 and its 768 programs |
| [lex224](src/MIXER/LEX224/rom/README.md) | `brain/src/MIXER/LEX224/rom/l224_v44_rom1.bin` | 2048 | `6b23629297af5863ca8b7ef456e5a087c7bc4775` | Lexicon 224 v4.4, ROM1 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224_v44_rom2.bin` | 2048 | `15421bb724dd625aebbb9b02cab3835c1a5f819a` | Lexicon 224 v4.4, ROM2 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224_v44_rom3.bin` | 2048 | `3bf78fb40a388ae460880bedaa57981fde6d1a81` | Lexicon 224 v4.4, ROM3 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224_v44_rom4.bin` | 2048 | `39edc38eefac7151033daec040fd50f8734d336f` | Lexicon 224 v4.4, ROM4 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224_v44_rom5.bin` | 2048 | `bb3f20cfd5f14be7d5b7da5b472f63daa0b3d501` | Lexicon 224 v4.4, ROM5 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224xl_v821_nvs1.bin` | 4096 | `94e0412945af672f81d92524c374a05805283a71` | Lexicon 224XL v8.21, NVS1 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224xl_v821_nvs2.bin` | 4096 | `2ffc01e0db79bf9cfeba8ab7072ae044e19851ab` | Lexicon 224XL v8.21, NVS2 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224xl_v821_nvs3.bin` | 4096 | `91be5ab71a8b147c69751e1bf4a4008a7a5e8943` | Lexicon 224XL v8.21, NVS3 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224xl_v821_nvs4.bin` | 4096 | `456ed0a2975d3086f8c90be83784fd25ccfa72fa` | Lexicon 224XL v8.21, NVS4 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224xl_v821_nvs5.bin` | 4096 | `edd589c88d70795831e4ab7e81f72f4ebe3b7e02` | Lexicon 224XL v8.21, NVS5 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224xl_v821_nvs6.bin` | 4096 | `711d9944162618688105a5f44fb8a1f1031d235d` | Lexicon 224XL v8.21, NVS6 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224xl_v821_nvs7.bin` | 4096 | `7e8db6ab5d493db82d0e315d2be44279de16ad1b` | Lexicon 224XL v8.21, NVS7 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224xl_v821_nvs8.bin` | 4096 | `248bc9c09d10612eb0eb08aa6c24e7ceaffc9cb0` | Lexicon 224XL v8.21, NVS8 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224xl_v821_sbc1.bin` | 2048 | `78b67ffb57abb9056f8258cd5cb5dbc0f5dfd5f2` | Lexicon 224XL v8.21, SBC1 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224xl_v821_sbc2.bin` | 2048 | `8b31b125448a261960c48f3ab9e03ae1ee76b514` | Lexicon 224XL v8.21, SBC2 (run at build time only) |
|  | `brain/src/MIXER/LEX224/rom/l224xl_v821_sbc3.bin` | 2048 | `4cb6f166eaff7d624aa1265e2aecc53324f0e207` | Lexicon 224XL v8.21, SBC3 (run at build time only) |

The jd990 also has wave ROMs, without which it builds but is silent: `jd990_wa.bin`, `jd990_wb.bin` and
`jd990_wc.bin`, or in their place the JD-800's three. Their sizes and sums are in its
[README](src/POLY/JD990/rom/README.md).

The ROM becomes part of the cell's program (`.incbin`), so the brain needs no file beside it, and a built
`cells/<name>` is as little to be given away as the ROM itself.

For a new cell with a ROM: put it in `cells/<name>/rom/`, write that folder's README.md and a row here, and
build the cell behind `twonk_rom()` in [CMakeLists.txt](CMakeLists.txt), which checks the SHA-1.
