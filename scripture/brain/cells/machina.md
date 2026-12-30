# machina: MACHINA, a drum machine on the DRUMS page

[![Listen: MACHINA, the kit TRX ROOM; the sample rate falls at the end](../../manual/sounds/drums-machina.avif)](../../manual/sounds/drums-machina.webm)

[![Listen: MACHINA, eight of its kits](../../manual/sounds/drums-machina-kits.avif)](../../manual/sounds/drums-machina-kits.webm)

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
| The panel, on the neon kit | [panel.lua](../../../brain/src/DRUMS/MACHINA/panel.lua) |
| The kits | [kits.lua](../../../brain/src/DRUMS/MACHINA/kits.lua); [kits.py](../../../brain/tools/mdref/kits.py) plays them and lists their levels |
| Tests | [test_machina.cpp](../../../brain/test/test_machina.cpp) (the sounds), [test_machina_cell.cpp](../../../brain/test/test_machina_cell.cpp) (the cell) |

## The panel

- Sixteen pads, a track each, named after the drum on it: a tap picks the track and plays it. TRX is cyan, EFM pink,
  GND yellow.
- The drum's name over the knobs opens the list of drums. Picking one gives the track that drum with its knobs where they
  start; its effects stay.
- DRUM: the drum's own knobs, up to eight, named as on the Machinedrum. EFFECTS: AMD and AMF (ring modulation), EQF and
  EQG, FLTF, FLTW and FLTQ (the window the filter lets through: its base, its width, its resonance), SRR (sample rate
  reduction). OUT: DIST, VOL, PAN, the output, and TRIM for the whole machine. A tall panel shows all three at once.
- KIT has sixteen kits: `<` and `>` step through them, a tap on the name opens the list. A kit sets all sixteen tracks. Anything set by hand is YOURS, and is kept
  in the session.

## A kit of your own among them

A kit is a row of sixteen drums in `kits.lua`, with the knobs and effects that are not as they start. The tracks have the
same part in every kit (1 bass drum, 2 snare, 5 and 6 the hats, 9 to 11 the toms ...; the list is at the head of the file),
so a pattern goes on when the kit changes. `python3 tools/mdref/kits.py "NAME"` (from `brain`) plays each track with the
cell's own drums and prints its peak, its loudness beside TRX ROOM's, its middle frequency, length and pitch, and marks what is far
off. The twelve from SLOW BOOM on were set by these numbers.

## A step's own settings

PITCH turns the drum's PTCH knob for that hit, as far as the knob goes (the clap, hats, cymbal, maracas and noise have
none); DECAY, CUT and RESO go over the track as on [the 707](tr707.md).

## Not there yet

The Machinedrum's LFOs, its delay and reverb sends, mute groups, the P-I and E12
machines, and its factory kits.
