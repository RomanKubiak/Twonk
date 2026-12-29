# The ROMs the ry30 cell needs

The Yamaha RY30's program ROM and its two wave ROMs:

| File | Chip | Bytes | CRC-32 | SHA-1 |
|---|---|---|---|---|
| `ry30_prog.bin` | XJ850A0, program v1.10 | 131072 | `806fa547` | `b7e00547c73b626ba2b775168cacc80ec2b5933b` |
| `ry30_xj293a0.bin` | XJ293A0, waves | 1048576 | `af86b7c3` | `896fe53da12590f3f0bbd002f85721bc2c820f8f` |
| `ry30_xj294b0.bin` | XJ294B0, waves | 1048576 | `6db60a90` | `54610aabb4b8ad1ccc826665034e7d98671ea1ee` |

They are often named `yamaha_ry30_prog.bin`, `yamaha_ry30_wave_XJ293A00.bin` and `yamaha_ry30_wave_XJ294B00.bin`.
They are not in the repository. Without all three, or with others, the cell is left out of the build with a
warning. The program ROM does not go to the brain: it is run once as the cell is built, to write down what it
tells the tone generator for each voice ([capture.cpp](../capture/capture.cpp)). See [ROMS.md](../../../../ROMS.md).
