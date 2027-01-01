# ppg: the PPG Wave 2.3, on the POLY page

[![Listen: PPG WAVE, programs 43, 76, 20](../../manual/sounds/poly-ppg.avif)](../../manual/sounds/poly-ppg.webm)

Eight voices of two wavetable oscillators each, a four-pole filter and an amplifier (see [cells.md](../cells.md) for
what a cell is). The instrument's own software, version 6, runs on a model of its 6809: it makes the wavetables, runs the
envelopes and the LFO, gives the voices to the keys and sets sixteen oscillators. Behind those the two voice boards are
modelled. The idea is Jacek Wieczorek's [usynth](https://github.com/Jacajack/usynth), which plays this instrument's
tables on an AVR; none of its code is here, as the software makes the tables itself.

**It needs ROMs**, which are not in the repository: the software's six EPROMs and the file of the factory sounds.
Which files, and where: [rom/README.md](../../../brain/src/POLY/PPG/rom/README.md).

| Part | Where |
|---|---|
| The cell: keeping the software's sound as the values are, notes, resting | [main.cpp](../../../brain/src/POLY/PPG/main.cpp) |
| What it says it is; each value's place in memory and in a program's 51 bytes | [Describe.hpp](../../../brain/src/POLY/PPG/Describe.hpp) |
| The processor, with its cycles | [Mc6809.hpp](../../../brain/src/POLY/PPG/Mc6809.hpp) |
| The boards: memory, MIDI, timer, converters, the sound board and its sound RAM | [Board.hpp](../../../brain/src/POLY/PPG/Board.hpp) |
| Filters, amplifiers, and the way down to the output's rate | [Analogue.hpp](../../../brain/src/POLY/PPG/Analogue.hpp) |
| The panel, on the neon kit; the list of programs | [panel.lua](../../../brain/src/POLY/PPG/panel.lua), [programs.lua](../../../brain/src/POLY/PPG/programs.lua) |
| Tests | [test_ppg.cpp](../../../brain/test/test_ppg.cpp), the panel in [test_cellui.cpp](../../../brain/test/test_cellui.cpp) |

Where it plays, its strip, its MIDI destination and how the session keeps it: as the [JD-990](jd990.md) on POLY, any
number up to four. It renders beside the core, a block behind.

## The values

A program's value rests at -1, "as the program has it" (`cell::addFollowing`), so a session holds the program's number
and what was changed. Texts are as the instrument's display has them: an ATTACK goes 0, 4, 8 ... 60.

| Value | Does |
|---|---|
| PROGRAM | 0 to 99. They have no names; 87 to 98 are empty but for 91 |
| LEVEL, TUNE, STEREO | a gain after it; cents; how far apart the voices stand |
| OCTAVE | moves the keys. The software knows none under MIDI's 28: those sound octaves higher |
| PROCESSOR | 1.5 MHz as it was. Faster, the steps of its envelopes and glides come closer together; their times stay |
| BENDER, MOD WHEEL, TOUCH, NOTE, VELOCITY, HIT | a player's hands, from the panel or modulated |
| MIDI CHANNEL | the channel it plays, or all |

A value turned is written where the software keeps the sound it plays, as its panel does, so held notes go on. Another
wavetable, or another program, is packed into the instrument's program 1 and called up by MIDI.

## The instrument

- **Sound board.** 25 MHz / 8 / 17 = 183.8 kHz: a slot for each oscillator, one for the processor. An oscillator adds
  its 15-bit step to 20 bits, whose upper seven are the place in a wave of 128 samples of 12 bits. Both oscillators of a
  voice share its converter.
- **Wavetables.** Making one takes the software about 0.7 s. The processor runs sixteen times faster meanwhile, so that
  another program is there after some 45 ms. Table 30 fills the *upper* 64 waves, and the cell has it made once at the
  start, so that UPPER WAVES always has something; chosen as the table, the one before would stay, so 29 is taken. Table
  31 is the sampled sounds. Waves 60 to 63 of each are triangle, pulse, square and saw.
- **Control voltages.** Each voice's are sampled some 400 times a second and smoothed by 33 nF over resistors that
  the software switches in when the steps are small.
- **MIDI.** The software has no touch over MIDI, and its velocity switches listen to its own keyboard. The board gives
  it both (`Board::write`, addresses 0x37 and 0x388). MIDI velocity also always makes a voice quieter, as in the
  instrument. SPLIT is not taken: the other half would be another program.

## What it was measured against

Waldorf's PPG Wave 2.V, run beside it with the same values. From it are the amplifier's curve, the filter's top octaves
and what EMPHASIS does; the rest came out right by itself.

| | Difference |
|---|---|
| Pitch | 0 to 4 cents |
| Filter's corner, CUTOFF 20 to 56 | within 10 % |
| LFO rate | within 10 % |
| Decay, release | the same up to 8, then up to half longer; releases within 15 % |
| The factory programs, level | mostly 0 to 3 dB |

It has not been compared with the real instrument. Waldorf's rolls off over 12 kHz; this one lets the steps of the waves
through, as the schematics have no filter there.

## Load

On the brain's Raspberry Pi 4, in percent of one core, and the longest block against the time there is for it:

| | Eight voices | Longest block |
|---|---|---|
| 1.5 MHz | 6 % | 8 % |
| 3 MHz | 8 % | 10 % |
| 6 MHz | 11 % | 15 % |
| A wavetable being made, 45 ms | | 27 % |

It rests about a second after the last sound.
