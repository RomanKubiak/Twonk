# virusc: the Virus C, on the POLY page

[![Listen: VIRUS C, a bass, a pad and a lead](../../manual/sounds/poly-virusc.avif)](../../manual/sounds/poly-virusc.webm)

The Access Virus C on the POLY page (see [cells.md](../cells.md)): the instrument's own firmware (OS 6.6) run on
lemus's model of its two processors (AGPL-3.0; the DSP by dsp56300's emulator, GPL-3.0). The 768 programs of its ROM,
181 values of a program, its effects, its arpeggiator in Twonk's time. It is not an insert, and its inputs are not
connected: the values that are about them are left out.

**It needs a ROM**, which is not in the repository: [rom/README.md](../../../brain/src/POLY/VIRUSC/rom/README.md).

| Part | Where |
|---|---|
| The cell: keeping the firmware's program as the values are, keys, clock, resting | [main.cpp](../../../brain/src/POLY/VIRUSC/main.cpp) |
| What it says it is | [Describe.hpp](../../../brain/src/POLY/VIRUSC/Describe.hpp) |
| A program's values: place in its 256 bytes, limits, texts | [Controls.hpp](../../../brain/src/POLY/VIRUSC/Controls.hpp) |
| The instrument, and what was changed in it | [upstream](../../../brain/src/POLY/VIRUSC/upstream/VERSION.txt) |
| The panel, on the neon kit; the lists it shows | [panel.lua](../../../brain/src/POLY/VIRUSC/panel.lua), [neon.lua](../../../brain/src/CELLS/runtime/neon.lua), [programs.lua](../../../brain/src/POLY/VIRUSC/programs.lua) |
| Tests | [test_virusc.cpp](../../../brain/test/test_virusc.cpp), the panel in [test_cellui.cpp](../../../brain/test/test_cellui.cpp) |

Where it plays, its strip, its MIDI destination and how the session keeps it: as the [JD-990](jd990.md) on POLY. It
renders beside the core, a block behind.

## The values

A program's value rests at -1, "as the program has it" (`cell::addFollowing`), so a session holds the program's
number and what was changed. On top:

| Value | Does |
|---|---|
| LEVEL | a gain after it |
| PROGRAM | 0 to 767: C0 to H127 as the unit counts them (its banks A and B are copies in its RAM of C and D) |
| KEYS AT ONCE | 1 to 16, 6 at first: one more, and the oldest goes. A key the pedal holds is one of them |
| CLOCK | TWONK'S: the arpeggiator, the LFOs and the delay that have a clock follow Twonk's tempo, as by MIDI clock. ITS OWN: the program's |
| CHANNEL | the MIDI channel it plays, or all |
| BEND, MOD WHEEL, TOUCH, NOTE, VELOCITY, HIT | a player's hands, from the panel or modulated |

The first 63 values can be modulated by Twonk: the four of these that a hand moves and fifty-nine of the program's. An
edit takes the firmware up to 15 ms, one after another, so a fast modulation arrives as steps. Controllers that a
keyboard sends are passed on where they are a player's (wheel, breath, foot and so on); the others are the program's own
values, and those are the panel's.

## The firmware, as read off it running

- It takes no MIDI for its first 9.5 s. The cell runs those as fast as it can when it starts, and then plays sixteen
  programs unheard: the DSP's code is compiled as it is first met, and these meet nearly all that the 768 have. So
  it is slow to start, and says so (`cell::alive`), or the core would give up on it after 5 s.
- The program it is editing is in its memory at 0, 256 bytes, as the ROM has it from 50000h on; the cell reads it to
  see whether an edit or a program came. A program takes 4 to 32 ms.
- An edit is `F0 00 20 33 01 00 70|71 40 value x F7`: page A or B, the single program.
- A factory program has an ON as 1 or 127.
- The delay and the reverb share their values: what DEPTH and LFO are for the one is ROOM and DAMPING for the other.
- It follows a MIDI clock at once, but after a gap in the clock its arpeggiator waits up to a beat, unless a START came
  first: the cell sends one whenever the clock begins again. When the clock ends it stays at the last tempo, and takes
  another only a second later.
- Some programs murmur on under -60 dBFS for ever (phasers, feedback); after 12 s of that it rests all the same.

## What it costs

It is the heaviest cell there is. A core's share on the brain, chords of six keys through 21 programs: 66 % on average,
84 % the heaviest program; four keys 63 %, eight 70 %; about 25 % with no key down; under 1 % at rest. Out of the box
lemus's core took half as much again; what was done about it is in
[VERSION.txt](../../../brain/src/POLY/VIRUSC/upstream/VERSION.txt), and the sound is the same sample for sample.

- **Its blocks are uneven**, up to nearly twice the average. So a block is made after the one before has gone out
  (`cell::Processor::after`), and a long one borrows from the next: one block more of delay, 11.6 ms.
- **When it gets too much** (over 85 % for a twentieth of a second) the oldest key goes, and the keys let go fade
  faster, until there is time again: voices that ring on cost as much as held ones. A pad with four voices a key and a
  long release may so keep fewer than six keys. In the measurement above 12 blocks of 2,100 were still late, all in two
  programs; with four keys none.
- It takes about 7 s to start.
- It rests two and a half seconds after its last sound.
