# The ROMs the ppg cell needs

Not in git (see [brain/ROMS.md](../../../../ROMS.md)). Without all seven the cell is left out of the build.

| File | Bytes | SHA-1 | What it is |
|---|---|---|---|
| `w23_64.bin` | 8192 | `7654e261d070f85e5a3a81eb12886b9b182b98d4` | PPG Wave 2.3, software version 6, EPROM at 4000 |
| `w23_66.bin` | 8192 | `d11fdc9854dbbde770991319e27b31bdcbe91bbf` | the same, at 6000 |
| `w23_68.bin` | 8192 | `b6ec8a4a239a857150e7e2a71f0d377c9483f2d9` | the same, at 8000 |
| `w23_6a.bin` | 8192 | `1819a4d0d0f2cda004fbe1d3834543cc544dd64e` | the same, at A000 |
| `w23_6c.bin` | 8192 | `97377515367c93cecfb19a198945b010872b0d59` | the same, at C000 |
| `w23_6e0.bin` | 8192 | `09bbd10fdc6e9d593c687a97f546a36683aa947f` | the same, at E000 (the set has two of them, which differ in the unit's number only: this is the first) |
| `w23fact.syx` | 10368 | `25cea6aa6d2b2446cc8ca1c4e341f0a911ac3de8` | the 100 factory programs: a SysEx dump behind a 128-byte MacBinary header |

They become part of the cell's program, so a built `cells/ppg` is as little to be given away as they are.
