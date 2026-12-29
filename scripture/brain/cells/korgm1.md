# korgm1: the M1, on the POLY page

[![Listen: M1, Piano, Organ 2, Universe](../../manual/sounds/poly-korgm1.avif)](../../manual/sounds/poly-korgm1.webm)

The Korg M1 on the POLY page (see [cells.md](../cells.md)): the instrument's own OS (rev. 19) run on lemus's model
of its processor, tone generator, filters and effects (AGPL-3.0). Its 100 factory programs, all 158 values of a
program, its two effects. It is not an insert: the M1 has no input.

**It needs ROMs**, which are not in the repository, and Korg's file of the factory sounds. Which files, and where:
[rom/README.md](../../../brain/src/POLY/KORGM1/rom/README.md).

| Part | Where |
|---|---|
| The cell: keeping the OS's program as the values are, notes, resting | [main.cpp](../../../brain/src/POLY/KORGM1/main.cpp) |
| What it says it is | [Describe.hpp](../../../brain/src/POLY/KORGM1/Describe.hpp) |
| A program's values: place in its 143 bytes, the edit page they are on, limits, texts | [Controls.hpp](../../../brain/src/POLY/KORGM1/Controls.hpp) |
| The names of its sounds, and what each effect's values are | [Tables.hpp](../../../brain/src/POLY/KORGM1/Tables.hpp) |
| The factory sounds taken in by the OS, when it is built | [capture.cpp](../../../brain/src/POLY/KORGM1/capture/capture.cpp) |
| The instrument | [upstream](../../../brain/src/POLY/KORGM1/upstream/VERSION.txt) |
| The panel, on the neon kit; the lists it shows | [panel.lua](../../../brain/src/POLY/KORGM1/panel.lua), [neon.lua](../../../brain/src/CELLS/runtime/neon.lua), [programs.lua](../../../brain/src/POLY/KORGM1/programs.lua) |
| Tests | [test_korgm1.cpp](../../../brain/test/test_korgm1.cpp), the panel in [test_cellui.cpp](../../../brain/test/test_cellui.cpp) |

Where it plays, its strip, its MIDI destination and how the session keeps it: as the [JD-990](jd990.md) on POLY, any
number of either up to four. It renders beside the core, a block behind.

## The values

A program's value rests at -1, "as the program has it" (`cell::addFollowing`), so a session holds the program's
number and what was changed. The two oscillators' are named `a.` and `b.`, the effects' `fx1.` and `fx2.`. On top:

| Value | Does |
|---|---|
| LEVEL | a gain after it |
| PROGRAM | 0 to 99 |
| CHANNEL | the MIDI channel it plays, or all |
| JOY < >, JOY UP, JOY DOWN, TOUCH, NOTE, VELOCITY, HIT | a player's hands, from the panel or modulated |

The first 64 values can be modulated by Twonk: the five of these that a hand moves, both MGs' speed and depth, the
detune, three of each effect and twenty-four of each oscillator. An edit takes the OS some 4 ms, 14 when it is on
another of its pages than the last, so a fast modulation arrives as steps.

An effect's values are called `1` to `7` and `mix`: which they are is up to the effect (`slotTable`). Another effect
than the program's starts as the OS starts it.

## The OS, as read off it running

- A program change is taken in its PROG mode (SysEx 4E, 2); its edits (SysEx 41) in EDIT PROG (3). The program is
  there 0.11 s after the change, and the first edit is taken 0.12 s after going back to EDIT PROG.
- An edit names a page and one of its eight values, 8 to 15 on the cable. **A value of 16 or more there stops the OS**
  with a system error, and 0 to 7 means whichever is selected.
- The pages are numbered as the mode shows them: with one oscillator the second one's are left out and the later ones
  move up (`pageIn`).
- What it edits lies in its memory at 1559h; writing there is not heard. The cell reads it to see whether an edit came.
- A held note goes on through an edit. A dump of the whole program ends it and is silent for 65 ms, so none is sent.
- **Two effects it does not have together**: the symphonic ensemble or the rotary speaker with anything else that
  sweeps ("Can't Select"). The panel dims them; asked for all the same, the one that was chosen stays and the other
  is none until it can be (`clash`).
- The ways a time is turned by velocity or key are sent as 0, 1, 2 for -, 0, +.

## What it costs

On the brain, a core's share: 24 to 29 % with eight keys down, whichever of the programs; its worst block of 512 took
44 % of the block's time. It rests a second and a half after its last sound is under -80 dBFS (its effects never fall quite silent), and then takes
nothing.
