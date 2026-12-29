# The ROMs the lex224 cell needs

Sixteen EPROMs, none of them in the repository. All have to be there, and these versions.

| File | Bytes | SHA-1 | What it is |
|---|---|---|---|
| `l224_v44_rom1.bin` | 2048 | `6b23629297af5863ca8b7ef456e5a087c7bc4775` | Lexicon 224 v4.4, ROM1 |
| `l224_v44_rom2.bin` | 2048 | `15421bb724dd625aebbb9b02cab3835c1a5f819a` | Lexicon 224 v4.4, ROM2 |
| `l224_v44_rom3.bin` | 2048 | `3bf78fb40a388ae460880bedaa57981fde6d1a81` | Lexicon 224 v4.4, ROM3 |
| `l224_v44_rom4.bin` | 2048 | `39edc38eefac7151033daec040fd50f8734d336f` | Lexicon 224 v4.4, ROM4 |
| `l224_v44_rom5.bin` | 2048 | `bb3f20cfd5f14be7d5b7da5b472f63daa0b3d501` | Lexicon 224 v4.4, ROM5 |
| `l224xl_v821_nvs1.bin` | 4096 | `94e0412945af672f81d92524c374a05805283a71` | Lexicon 224XL v8.21, NVS1 |
| `l224xl_v821_nvs2.bin` | 4096 | `2ffc01e0db79bf9cfeba8ab7072ae044e19851ab` | Lexicon 224XL v8.21, NVS2 |
| `l224xl_v821_nvs3.bin` | 4096 | `91be5ab71a8b147c69751e1bf4a4008a7a5e8943` | Lexicon 224XL v8.21, NVS3 |
| `l224xl_v821_nvs4.bin` | 4096 | `456ed0a2975d3086f8c90be83784fd25ccfa72fa` | Lexicon 224XL v8.21, NVS4 |
| `l224xl_v821_nvs5.bin` | 4096 | `edd589c88d70795831e4ab7e81f72f4ebe3b7e02` | Lexicon 224XL v8.21, NVS5 |
| `l224xl_v821_nvs6.bin` | 4096 | `711d9944162618688105a5f44fb8a1f1031d235d` | Lexicon 224XL v8.21, NVS6 |
| `l224xl_v821_nvs7.bin` | 4096 | `7e8db6ab5d493db82d0e315d2be44279de16ad1b` | Lexicon 224XL v8.21, NVS7 |
| `l224xl_v821_nvs8.bin` | 4096 | `248bc9c09d10612eb0eb08aa6c24e7ceaffc9cb0` | Lexicon 224XL v8.21, NVS8 |
| `l224xl_v821_sbc1.bin` | 2048 | `78b67ffb57abb9056f8258cd5cb5dbc0f5dfd5f2` | Lexicon 224XL v8.21, SBC1 |
| `l224xl_v821_sbc2.bin` | 2048 | `8b31b125448a261960c48f3ab9e03ae1ee76b514` | Lexicon 224XL v8.21, SBC2 |
| `l224xl_v821_sbc3.bin` | 2048 | `4cb6f166eaff7d624aa1265e2aecc53324f0e207` | Lexicon 224XL v8.21, SBC3 |

The dumps going round name them `ROM1 2716.BIN` to `ROM5`, `NVS1 2732.BIN` to `NVS8` and `SBC1 2716.BIN` to `SBC3`.

The build makes `lex224.bank` and `lex224xl.bank` of them here (`../bank.sh`): the firmware is run, its controls moved,
and what it makes of each program written down. The XL's takes some four minutes, the first time only: the banks stay
here, ignored by git like the ROMs. Delete them to have them made again.

See [ROMS.md](../../../../ROMS.md).
