# prophet/roms: your own files

Everything here except this README is ignored by git, and the build uses whatever it finds.
upstream's generators (`upstream/tools/vs_data/`) recognise each file by its contents, so the
file names don't matter. Without any files the firmware still builds: waves 32-125 come from
upstream's harmonic table, and the only program is an init program.

| File | What it adds |
|---|---|
| **Behringer Pro VS Mini firmware** | **QSPI image**: waves 0-31 (user RAM on the original VS) and the Mini's ADSR times, which are needed to play its patches. **Program image** (firmware 2.0 or later): the chord sets. |
| Prophet VS OS r1.2 ROM | Exact waves 32-125 and exact envelope, LFO, velocity and glide tables. Either one 64 KiB image or the two 32 KiB EPROMs. |
| `.syx` banks | Embedded in the image as the factory bank: a VS bank (`F0 01 0A 64 ...`, 100 programs), single VS programs, or a Pro VS Mini patch bank (`F0 00 20 32 ...`, 32 patches; needs the QSPI image for its ADSR times). |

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
