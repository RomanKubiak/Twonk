# resonator/ — Rings, as unracked-vst's Resonator plays it, as a cell

This cell is **GPL-3.0-or-later** (`upstream/LICENSE`). Read this before moving any of it anywhere else.

## Where it comes from

[unracked-vst](https://github.com/stevelittlefish/unracked-vst) by Little Fish Audio has a plugin,
Resonator, that is Mutable Instruments Rings as an audio effect. Its DSP is Emilie Gillet's `rings/dsp`
from [eurorack](https://github.com/pichenettes/eurorack), used unchanged, with stmlib; around it the
plugin does what the module's firmware does (`cv_scaler.cc`, `ui.cc`, `rings.cc`). `upstream/VERSION.txt`
names the commit.

| Here | Upstream | Licence |
|---|---|---|
| `upstream/rings/` | eurorack `rings/dsp`, `rings/resources.*` (eurorack `f4cfa76`) | MIT (`upstream/LICENSE.eurorack`) |
| `upstream/stmlib/` | stmlib `dsp/`, `utils/`, `stmlib.h` (`e3bd7c9`) | MIT (`upstream/stmlib/LICENSE`; its GPL part, `programming/serial`, is not here) |
| `upstream/mb/` | unracked-vst `src/mb_resample.*`, `mb_arena.h`, `mb_fifo.h`, `mb_safe.h`, `third_party/eurorack/mb_shim.h` | GPL-3.0-or-later |
| `main.cpp` | `plugins/resonator/resonator.cpp`: the same blocks, laws, hysteresis, noise gate, AUTO input, strum queue, clip and output | GPL-3.0-or-later |
| `upstream/resonator.cpp`, `resonator_params.h`, `resonator.md` | kept to compare with; not built | GPL-3.0-or-later |

All of it is unchanged. `panel.lua` and `presets.txt` are Twonk's, and under the same licence as they are
part of the same program. The plugin has no presets; these are new.

## What was left out

The CV jacks and attenuverters (the mod matrix moves the knobs instead), the panel's tuning marks and
its look, and the plugin's second build as an instrument.

## Why it is a cell, and why that matters

As `src/DRUMS/GEONKICK/README.md` explains: a cell is a process of its own that the core talks to through a
general contract, so the GPL covers this folder and the program built from it, not the core. Nothing
here may be linked into the twonk target; to ship a Twonk without it, leave out its `twonk_cell` line and
`fx::resonator` stays in the list as a slot that plays dry.
