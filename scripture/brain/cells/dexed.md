# dexed: a DX7, on the POLY page

[![Listen: DEXED, electric piano, brass, steel drum](../../manual/sounds/poly-dexed.avif)](../../manual/sounds/poly-dexed.webm)

The DEXED (see [cells.md](../cells.md)): [Dexed](https://github.com/asb2m10/dexed)'s model of Yamaha's DX7, six
operators and 32 algorithms, with a panel of our own made for a finger. GPL-3.0, its engine (msfa, once Google's)
Apache-2.0. It needs no ROM: the 1056 voices it has come with Dexed.

| Part | Where |
|---|---|
| The cell: values, texts, MIDI, resting | [main.cpp](../../../brain/src/POLY/DEXED/main.cpp), [Describe.hpp](../../../brain/src/POLY/DEXED/Describe.hpp) |
| Sixteen notes, MONO, UNISON, the way out | [Synth.hpp](../../../brain/src/POLY/DEXED/Synth.hpp) |
| A voice's 145 values, packed and unpacked | [Voice.hpp](../../../brain/src/POLY/DEXED/Voice.hpp) |
| The user's cartridges | [Cards.hpp](../../../brain/src/POLY/DEXED/Cards.hpp) |
| Dexed's files, and the one change to them | [upstream/VERSION.txt](../../../brain/src/POLY/DEXED/upstream/VERSION.txt) |
| What stands in for JUCE and its libraries | [shims](../../../brain/src/POLY/DEXED/shims) |
| The panel; the algorithms' routes | [panel.lua](../../../brain/src/POLY/DEXED/panel.lua), [algorithms.lua](../../../brain/src/POLY/DEXED/algorithms.lua) |
| Tests | [test_dexed.cpp](../../../brain/test/test_dexed.cpp) |

## The sound

It is Dexed's: `test_dexed` plays chords through the cell and through the engine as Dexed's own loop drives it, with seven
voices on each of the three engines, and what they differ by is more than 60 dB under the sound. The engines are three ways to work out
an operator: MODERN (24 bits), MARK I (the DX7's logarithms; what it starts with) and OPL (a sound card's).

One change to the engine: a value turned while a note sounds leaves its envelope where it is. Upstream's jumps to the
third step at every change, so an LFO on any value would have cut each note short.

Not the DX7's, nor Dexed's:

- BRIGHT, ATTACK, DECAY, RELEASE: over whichever voice, all operators at once. BRIGHT turns up those that bend others
  and leaves those that are heard.
- UNISON, two to four of the sixteen notes a key, DETUNE between them; WIDTH, which puts neighbouring keys (or UNISON's
  notes) apart from left to right. At 0 it is mono, as a DX7 is.
- The low pass is Dexed's (Obxd's filter); OPEN, it is out of the way.

Left out: microtuning, MPE, sending voices to a real DX7.

A value stands at -1 while it is as the voice has it (`cell::addFollowing`): it is dim on the panel, lit once turned, and
two quick taps give it back. AS IT WAS gives all of them back. The first 64 values, which the core's LFOs can reach, are
those over every voice, the LFO, the algorithm, and each operator's level, tuning and rates 1, 2 and 4.

## The panel

- PLAY: the algorithm as a picture, each operator as full as it is loud on the last key; a tap opens it. The feedback goes round in
  red. ALGORITHM shows all 32 to pick from. Beside it the six levels as faders, and what is over every voice.
- OPERATOR: the envelope's four corners to pull (sideways the rate, up and down the level), the other five thin behind
  it; how its level goes with the keys, L and R to pull through the middle, the break key along the top; its tuning. COPY
  and PASTE carry an operator to another.
- LFO: the LFO, how far it reaches each operator, the pitch envelope.
- VOICES: 33 cartridges of 32, the user's own, and MINE. KEEP saves the sound there: the voice it began with and all that was
  turned, as every cell's own presets are kept.
- SETUP: the engine, the keys, and what wheel, aftertouch, breath and foot move.

## Cartridges

`.syx` files in the `cartridges` folder beside the brain's `cells` (`~/twonk/cartridges`; `TWONK_CARTRIDGES` names
another) come up under VOICES, CARTRIDGES within two seconds: a cartridge's dump of 32 voices, or files of single voices. Up to 48.
Each keeps its number, written in the folder's `numbers.txt`, as that is what a session remembers; while its file is
gone, its voices are a plain sine and say NOT HERE.

Voices that come from Yamaha's own ROM cartridges are not in the repository.

## What it costs

On the brain (Pi 4), all sixteen notes held: 2 to 3 % of a core MODERN, 3 to 4 % MARK I, 4 to 5 % OPL, and one more for the filter.
Silent and with no key held it does nothing.
