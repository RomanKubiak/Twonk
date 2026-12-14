# limbs/prophet/roms: your own files

Everything here except this README is ignored by git, and the build uses whatever it finds.
upstream's generators (`upstream/tools/vs_data/`) recognise each file by its contents, so the
file names don't matter. Without any files the firmware still builds: waves 32-125 come from
upstream's harmonic table, and the only program is an init program.

| File | What it adds |
|---|---|
| **Behringer Pro VS Mini firmware** | **QSPI image**: waves 0-31 (user RAM on the original VS) and the Mini's ADSR times, which are needed to play its patches. **Program image** (firmware 2.0 or later): the chord sets. |
| Prophet VS OS r1.2 ROM | Exact waves 32-125 and exact envelope, LFO, velocity and glide tables. Either one 64 KiB image or the two 32 KiB EPROMs. |
| `VS-WAVES.DAT` | Waves 32-127 when there is no VS ROM. `build.sh` writes it from the Evolver's dump (`../evolver/src/RomWaveshapes.cpp`): the Evolver's shapes 1-96 are the VS's ROM waves. With a ROM here, the ROM's waves win. |
| VS wave dump (`F0 01 0A 7F ...`, 12293 bytes) | Waves 0-31 (the original VS's user RAM) as the factory waves, at start-up and on Factory Reset. Waves stored on the board go over them. The VS factory set is in [vectorsurgeon](https://github.com/juvation/vectorsurgeon) (`patches/vs_preset_waves.syx`, with its programs in `vs_preset_patches.syx`); here as `VS factory waves.syx` and `VS factory programs.syx`. Its other banks and wave sets are in `vectorsurgeon/`, which the build doesn't read: send them over MIDI. |
| `.syx` banks | Embedded in the image as the factory bank: a VS bank (`F0 01 0A 64 ...`, 100 programs), single VS programs, or a Pro VS Mini patch bank (`F0 00 20 32 ...`, 32 patches; needs the QSPI image for its ADSR times). |

The zips as downloaded are not read: unpack what is needed. For the VS OS r1.2 that is the
two EPROMs of "Sequential Circuits (SCI) Prophet VS v1.2 [High and Low].zip", here as
`vs-12-msb.bin` and `vs-12-lsb.bin`. v1.0 and v1.1, and the Prophet 2000/2002 images, are
other firmware that the generator doesn't take.

**Encrypted Behringer updates.** Synthtribe stores the Mini's firmware encrypted, and upstream
ships no decryption. `gen_pvm.py` reads:
- unencrypted images;
- encrypted ones, if a `pvm_decrypt.py` with `decrypt(bytes) -> bytes` sits next to them.

After adding or changing files, run `./build.sh` again. Configure notices the change and reruns
the generators. Its output says what was found, for example:

```
-- prophet: Without ROM. Waves: harmonic table vs_wave_harmonics.txt
-- prophet: ADSR times:  no QSPI image found
-- prophet: 0 bank file(s), 0 bytes
```

The banks embedded here are what Factory Reset (NRPN 16:23 = 127) returns to. Once a program
has been written or a bank received over MIDI, the bank stored in flash takes precedence.
