# machina: MACHINA, a drum machine on the DRUMS page

[![Listen: MACHINA, the kit TRX ROOM; the sample rate falls at the end](../../manual/sounds/drums-machina.avif)](../../manual/sounds/drums-machina.webm)

Twonk's own drum machine: sixteen tracks, any of 24 synthesized drums on each, every track through its own effects.
The drums are our own models, tuned against the Elektron Machinedrum's TRX, EFM and GND machines; it needs no ROM and
plays no samples. `+ TAB`, then MACHINA, puts it on a tab of its own: sixteen sequencer tracks and five mixer strips
(MAIN, a stereo pair, and OUT C to F).

| Part | Where |
|---|---|
| The cell: hits to the tracks, the mix, the meters | [main.cpp](../../../brain/src/DRUMS/MACHINA/main.cpp) |
| Its values, the list of drums, the kit it comes with | [Describe.hpp](../../../brain/src/DRUMS/MACHINA/Describe.hpp) |
| The drums | [Machina.hpp](../../../brain/src/DRUMS/MACHINA/Machina.hpp): `Trx*.hpp`, `Efm.hpp`, `Gnd.hpp`, on `Kit.hpp` and `Curves.hpp` |
| A track's effects | [TrackEffects.hpp](../../../brain/src/DRUMS/MACHINA/TrackEffects.hpp) |
| How near they are to the machine, and how that was measured | [mdref](../../../brain/tools/mdref/README.md) |
| 44.1 kHz to the core's rate, hits on their sample, rest | [BoardPlayer.hpp](../../../brain/src/CELLS/runtime/BoardPlayer.hpp); the resampler is lemus's, from [r100](r100.md) (AGPL-3.0) |
| The panel, on the neon kit; the other kits | [panel.lua](../../../brain/src/DRUMS/MACHINA/panel.lua) |
| Tests | [test_machina.cpp](../../../brain/test/test_machina.cpp) (the sounds), [test_machina_cell.cpp](../../../brain/test/test_machina_cell.cpp) (the cell) |

## The panel

- Sixteen pads, a track each, named after the drum on it: a tap picks the track and plays it. TRX is cyan, EFM pink,
  GND yellow.
- The drum's name over the knobs opens the list of drums. Picking one gives the track that drum with its knobs where they
  start; its effects stay.
- DRUM: the drum's own knobs, up to eight, named as on the Machinedrum. EFFECTS: AMD and AMF (ring modulation), EQF and
  EQG, FLTF, FLTW and FLTQ (the window the filter lets through: its base, its width, its resonance), SRR (sample rate
  reduction). OUT: DIST, VOL, PAN, the output, and TRIM for the whole machine. A tall panel shows all three at once.
- KIT steps through the kits that come with it, and sets all sixteen tracks. Anything set by hand is YOURS, and is kept
  in the session.

## A step's own settings

PITCH turns the drum's PTCH knob for that hit, as far as the knob goes (the clap, hats, cymbal, maracas and noise have
none); DECAY, CUT and RESO go over the track as on [the 707](tr707.md).

## Not there yet

The Machinedrum's LFOs, its delay and reverb sends, mute groups, the P-I and E12
machines, and its factory kits.
