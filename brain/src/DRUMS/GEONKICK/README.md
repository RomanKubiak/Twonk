# geonkick/ — percussion synthesis, as a cell

This cell is **GPL-3.0**. Read this before moving any of it anywhere else.

It is not the only GPL code in the tree: `third_party/residfp` (reSIDfp, the SID emulation of the
CHIP page) is GPL-2.0-or-later, and the core links it statically through the `chipemu` library.
That one is the core's own question, separate from this folder; it is noted here so that nobody
reads this cell as the line between a GPL and a non-GPL Twonk.

## Where it comes from

`upstream/` is the DSP layer of [geonkick](https://github.com/quamplex/geonkick) by Quamplex,
copied as it is. `upstream/VERSION.txt` records the commit it was taken at. Nothing in `upstream/`
is patched — the JACK backend is the only part left out (`gkick_jack.c`, `gkick_jack.h`), and
because upstream guards every use of it with `#ifdef GEONKICK_AUDIO_JACK`, which this cell does not
define, no edit was needed to drop it. Keeping it unpatched is deliberate: a later version can be
dropped in by copying the folder again.

`upstream/quamplex_dsp_tools/` is GPL-3.0 as well, and carries its own copy of the licence.

Geonkick's GUI does not come with it. Upstream draws with a toolkit of its own (*redkite*, on cairo)
and parses presets with rapidjson and samples with libsndfile; none of that is here. The vendored
DSP is plain C with no dependency but the C library and pthreads.

## Why it is a cell, and why that matters

A cell is a **process of its own**. The core starts it, feeds it through a shared memfd and futexes
(`src/CELLS/cell/Abi.hpp`), and links none of its code. Geonkick's GPL-3.0 therefore covers this
folder and the program built from it, and stops at that boundary: the core is a separate program
that talks to it at arm's length, as it does to twenty other cells through the same generic
contract.

That is a judgement, not a certainty. The FSF treats shared memory with intimate shared structures
as more entangling than a pipe or a socket. The argument that these are separate works is that the
cell ABI is a general plugin contract that long predates this cell and that every unrelated cell
uses unchanged — it is in no way shaped around geonkick. If that boundary is ever crossed — if any
of `upstream/` is linked into the core, or the core starts calling geonkick's API directly — the
whole core becomes a GPL-3.0 derivative work and has to be distributed under GPL-3.0 with source.
So: **nothing in `upstream/` may be added to the `twonk` target.**

## What it does and does not do

Geonkick re-synthesises the whole hit into a buffer whenever a parameter changes, on a worker
thread, and playing a note plays that buffer back. The audio thread only ever reads a finished
buffer, which suits a cell well. It also decides how `Geonkick::set` works: a setter is a
re-synthesis, and the core writes every control every block, so a value is passed on only when it
has really moved.

**The envelopes are not on the knobs.** Geonkick's sound is mostly the shape of its envelopes, which
are lists of points; the cell ABI carries values, not curves. So the envelopes come with a preset:
the control PRESET (`gk.preset`) names one of the factory presets built into the cell
(`Shapes.inc`), and when it changes the cell loads that preset's envelopes (the kick's amplitude,
filter cutoff and Q, distortion drive and volume; each oscillator's amplitude, frequency, pitch
shift, noise density, filter cutoff and Q, distortion drive and volume), their apply types, the FM
amounts, the noise seeds, the sampled oscillators' samples and whether the output is tuned, as
upstream's own app loads a preset (`src/InstrumentState.cpp`). It starts from geonkick's defaults,
as `prepare` found them, so what a preset leaves out is as a fresh synthesiser has it; PRESET 0 is
those defaults. The knobs then scale what the envelopes draw, as upstream's knobs do. Loading a
shape happens on the cell's processing thread and allocates (geonkick copies the points); it is
done only when PRESET changes.

## As a DRUMSYNTH model

It is the GEONKICK model of the drum tracks: a cell for each voice that plays it, started while the
track is in use (`src/DRUMS/DrumSynth.cpp`). The controls, their names, ranges and defaults are the core's
(`gk.*` in `src/DRUMS/DrumParams.cpp`), and they arrive as the core keeps them: a switch or a choice as
its index, a frequency in Hz, the length in seconds, a pitch in semitones, a filter's Q and a
drive as upstream's knobs give them (1..1000, 1..63), amplitudes 0..4, the rest in 0..1. A hit
comes over the MIDI ring at its own frame (`src/CELLS/cell/Drum.hpp`); it strikes key 69 plus its
pitch with the output tuned, so a step's pitch is heard, and lets the key go when its gate runs out
(which NOTE OFF playback hears). A preset whose output is not tuned plays its own pitch whatever the
step's. The wave choice SAMPLE plays the sample the preset brought, and is silent without one.

One instrument and one stereo pair: upstream is a kit of sixteen with sixteen outputs, and a cell is
one voice in one slot — which is also how the drum tracks are built, a voice to a track.

## The presets

`tools/geonkick_presets.py` reads upstream's preset packs (`presets/*.tar*` of a geonkick checkout,
the commit in `upstream/VERSION.txt`) and writes the GEONKICK presets of the drum tracks
(`src/DRUMS/GEONKICK/GeonkickKits.inc`: the knobs) and their shapes (`Shapes.inc`: what the knobs do not hold):
102 presets, filed in the picker under their pack.

Each pack carries its licence in the README inside its archive (the repository's `presets/` folder
itself says nothing, which is why an earlier note here said they had none):

| Pack | Author | Licence | Presets |
|---|---|---|---|
| DigitalSamba | Bart Brouns | CC-BY-SA 4.0 | 16 |
| DSoS | Dark Side of Synth | CC-BY 4.0 | 5 |
| GeonkickBells | Geonkick (geonkick.org) | CC0 1.0 | 16 |
| HaraldReveryKicks | Harald Revery | CC0 1.0 | 7 |
| SPKickPresetsVol1 | Oleh Bardiuk | CC0 1.0 | 17 |
| TimeKit | Iurie (geonkick.org) | CC-BY 4.0 | 8 |
| ToniLinkTechnoKicks | Toni Link | CC-BY 4.0 | 20 |
| UnfaTutorial | Unfa | CC-BY 4.0 | 13 |

The converted presets keep those terms: the CC-BY packs ask for the credit above wherever they are
shipped, and what is made from DigitalSamba stays CC-BY-SA 4.0.

Left out: **AVL-Drumkit** (CC-BY-SA 3.0, after the AVL Drumkits samples) is sixteen four-second
recordings played back, 12 MB of samples, a sampler rather than synthesis and too big to lock into
every drum voice's cell; the **kits** (`.gkit`) hold the same instruments as the packs' `.gkick`
files; the **compressor** a preset may set is not in the DSP geonkick ships.
