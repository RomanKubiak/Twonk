# sher: the SHER insert

[![Listen: SHER, Break Pump](../../manual/sounds/fx-sher.avif)](../../manual/sounds/fx-sher.webm)

Two resonant filters after the Sherman Filterbank 2, with its overdriven input, envelope, follower, LFO,
FM and AM (see [cells.md](../cells.md)): [SHER](https://github.com/sunskiefer/SHER) 0.1.4, a plugin for
the MPC, its engine unchanged.

**PolyForm Noncommercial 1.0.0**: not an open source licence. The cell must not be part of a Twonk that
is sold ([README](../../../brain/src/MIXER/SHER/README.md), which also says how to leave it out and what
differs from upstream). Nothing in `src/MIXER/SHER` may be linked into the core.

| Part | Where |
|---|---|
| The cell: values, texts, meters, sidechain, stereo, HIT | [brain/src/MIXER/SHER/main.cpp](../../../brain/src/MIXER/SHER/main.cpp) |
| The engine | `brain/src/MIXER/SHER/upstream/` |
| The panel | [brain/src/MIXER/SHER/panel.lua](../../../brain/src/MIXER/SHER/panel.lua) |
| The 96 presets | [brain/src/MIXER/SHER/presets.lua](../../../brain/src/MIXER/SHER/presets.lua), made by [brain/tools/sher_presets.py](../../../brain/tools/sher_presets.py) |
| Tests | [test_sher.cpp](../../../brain/test/test_sher.cpp), the panel in [test_cellui.cpp](../../../brain/test/test_cellui.cpp) |

## The panel

A rack strip and a full view ([the rack strips](../cells.md#the-rack-strips)). The strip has the preset, DICE, HIT, both filters and
what plays on them; the full view all 75 values, nothing behind a page:

- **Top edge**: the preset with `<` and `>` (a tap on its name opens the list of 96), INIT, DICE, a
  window with filter 1's frequency and the value last touched, and the levels in and out.
- **Face**: the knobs and switches where the hardware has them. A tap on a switch's upper or lower half
  moves it that way. With the switch at FOLLOW, the A, S and R knobs are the follower's. Two taps on a knob
  put it back as it was when fresh.
- **Foot**, what the hardware has on its back or not at all, a colour each:

| Section | What |
|---|---|
| TRIGGER | TRIG (how loud a sound opens the envelopes), HIT, what triggers each envelope, AR on, the fast ranges |
| MOTION | the envelope onto the LFO's speed and depth, the follower's focus and source, LFO SYNC (SPEED then steps through divisions of the beat) |
| FM + AM | the amounts of the sidechain and where each comes from, the wave FM takes |
| CHARACTER | CLEAN, MEASURED, AGED, or CUSTOM: noise, hum, bleed and asymmetry by hand |
| PRE EQ | three bands in front of the filters and their curve |
| OUT | trim, wet, width, ceiling, SOURCE, which filter goes where, SAFETY, the curve of BYP/EFF, QUALITY |

Grey: what does nothing as the switches stand.

## Played

A sound over TRIG opens the AR, which lets the filters be heard, and the ADSR, which ENV 1 and ENV 2
bring to the frequencies. A quiet track that stays silent needs more TRIM, a lower TRIG, or AR off. On
MIDI channel 16 the hardware's trigger notes work too. With FM FROM, AM FROM, FROM or FOLLOWS at
SIDECHAIN, the track patched to it on MIX > ROUTING ([routing.md](../routing.md)) is listened to.

With RESO high the filters sound by themselves; SAFETY in OUT holds the level under CEILING.

## What it costs

On the brain (a Pi 4), of one of its four cores:

| QUALITY | MONO | STEREO |
|---|---|---|
| LOW | 4.1 % | 6.9 % |
| MID | 5.9 % | 10.5 % |
| HIGH | 10.0 % | 19.3 % |

With the AR shut and a second of silence nothing is worked out until something comes.

## Against upstream

`test_sher` plays each of the 96 presets through the cell, with the values of `presets.lua`, and through
the engine alone, with upstream's own: the two are the same to the last bit on x86-64.
