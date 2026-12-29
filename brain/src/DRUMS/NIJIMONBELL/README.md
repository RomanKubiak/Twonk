# nijimonbell/: an 808 cowbell, vendored

From [Nijimon Bell](https://github.com/hergezod/Nijimon-Bell) by hergezod, **MIT** (see
`upstream/LICENSE`; `upstream/VERSION.txt` records the commit it was taken at). MIT asks only that
the copyright notice travels with it, so this cell puts no obligation on the rest of Twonk.

## What is here

| Path | What |
|---|---|
| `upstream/dsp/` | The plugin's engine, unchanged: `CowbellEngine` (four voices, GAIN's saturation, a clip guard), `CowbellVoice` (two detuned pulses at 540 and 800 Hz for C4, a bandpass, drive, a bit crusher past half DRIVE, a damping low pass), `CowbellModel.h` (its constants) |
| `upstream/State.h` | Its knobs (`ParameterValues`) and its five presets; the VST3 state functions it declares are not built |
| `upstream/assets/` | The car, the city and the unicorn of its editor, unchanged. The README upstream says where they come from: the city is public domain (publicdomainvectors.org), the horse is Zainal Arifin's free icon on IconScout (the horn added upstream), the car is from Magnific's car silhouettes (tweaked upstream) |
| `NijimonBell.hpp/.cpp` | The DRUMSYNTH model around the engine (`src/CELLS/runtime/Drum.hpp`) |
| `main.cpp` | The cell |

The VST3 wrapper, the ThorVG editor and the build are left out; the brain draws the editor itself.

## As a DRUMSYNTH model

It is the BELL model of the drum tracks: a cell for each voice that plays it (`src/DRUMS/DrumSynth.cpp`).
Its controls are the plugin's five knobs in its order (BITE, DECAY, TONE, DRIVE, GAIN, 0..1, ids
`nb.*`), and TUNE, ours: the plugin is played by the MIDI note (C4 is 540/800 Hz), a drum track
by its step's pitch, so TUNE (-24..+24 semitones) and the step's pitch are added to C4. A hit's
level is the note's velocity; its cutoff moves TONE, its decay DECAY and its reso BITE by up to
half their range, for that hit alone (what GROOVE moves over a pattern).

Presets (`src/DRUMS/DrumPresets.cpp`, group NIJIMON BELL): the plugin's five, MIDNIGHT FART to SMOKE
VOMIT, and five tunings of ours (group TUNED). test_drum_cells plays each of the ten through the
core and compares it with the engine alone: the same, sample for sample.

## The panel

`src/DRUMS/NIJIMONBELL/BellPanel.cpp` draws the plugin's editor in the brain's glitch style: its three pictures turned
into 8-bit sprites by `tools/nijimon_sprites.py` (rsvg-convert, then runs of one colour in
`src/DRUMS/NIJIMONBELL/NijimonSprites.inc`), with a neon edge, the city's windows flickering and the scene reflected on
the road in scanlines; the burnout smokes harder and the picture tears (rows jump, the colours split)
when the track's level jumps, which is a hit. Under it, or beside it on a wide panel: the preset
(where there is room; the model bar above has it too), the six knobs with upstream's ring of ticks,
and the L/R meter, -48 to 0 dB, with CLIP.
