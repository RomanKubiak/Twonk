# Wave Alchemy packs: KPR-77, DRM1, MS-20

Three commercial multi-sampled packs for the core's sampler tracks. Each zip becomes one or more
machines.

- **Samples:** Wave Alchemy's *Tape KPR-77*, *DRM Drums* (Vermona DRM1) and *MS-20 Mini Drums*,
  44.1 kHz / 24-bit mono. The zips (`samples/korg-kpr-77.zip`, `vermona-drm.zip`, `ms20.zip`) are
  licensed to their owner. They're in `.gitignore` and never go to a remote; copy them into
  `brain/samples/` by hand on a new build host.
- **Mapping:** `tools/build_packs.py` writes it from the file names, using the `LAYERED` table
  there: one expression per machine that takes each file's sound, accent layer and round robin
  out of its path. The vendors' Battery, Kontakt, HALion and NN-XT kits in the zips aren't used.

Build and deploy:

```
python3 -I samples/tools/build_packs.py korg-kpr-77 vermona-drm ms20   # or no names: every pack
brain/build.sh deploy atom@twonk                                       # copies brain/samples/packs/ with the app
```

## The machines

| Machine (short) | From | Sounds | Per sound |
|---|---|---|---|
| KPR-77 (KPR) | `tape clean/` | 10 | 3 accent layers × 5 round robins (the flams: 3 layers) |
| KPR-77 SAT (KPRS) | `tape saturated/` | 10 | the same |
| KPR-77 DRIVE (KPRD) | `driven kit/` | 10 | 3 accent layers |
| DRM1 (DRM) | every folder | 12 | 4 accent layers × 8 round robins |
| MS-20 (MS20) | `processed drums/` | 13 | 4 to 68 variations |
| MS-20 RAW (MS2R) | `unprocessed drums/` | 13 | 4 to 53 variations |

The sounds sit on notes from 36 up in name order, as in every drum machine pack:
- **KPR-77:** clap, closedhat, cymbal, hitom, hitomflam, kick, lotom, lotomflam, openhat, snare.
  The metronome click is left out.
- **DRM1:** clap, clave, closedhat, cowbell, cymbal, hitom, kick, lotom, midtom, openhat, snare1,
  snare2.
- **MS-20:** block, clave, closedhat, conga, cowbell, kick, openhat, patch (the vendor's "example
  patches"), ride, rimshot, snare (the noise-gated one included), splash, tom.

How they play:
- **Velocity:** a step's velocity picks the layer, soft to hard, split evenly across 0..127. On
  the KPR-77 and DRM1 a layer is an accent level of the machine. On the MS-20 it's one of the
  library's named variations, in name order, like the ATTACK pack.
- **Level:** velocity doesn't scale the level as well (`amp_veltrack=0`). Each layer plays at
  the level it was recorded at, so the MS-20's first variation isn't near silent.
  Played through liquidsfz on 2026-12-15, every sound peaks at 0.28–0.39 at velocities 20 and 127.
- **Round robins:** each hit plays a layer's next take (`seq_length`, `seq_position`), so a
  repeated note isn't the same sample every time.
- **Hi-hat choke:** the open hat is cut off by the closed hat (`group` / `off_by`). As with the
  open-source kit, this works only inside one track's SFZ instance.
- **Rate:** resampled to 48 kHz with sox, 1 dB down first because some samples peak at full
  scale. A handful of MS-20 files still clip a single sample in the converter.
