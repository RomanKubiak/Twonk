# hr16b: the HR-16:B, a drum machine on the DRUMS page

[![Listen: HR-16:B, an electro beat](../../manual/sounds/drums-hr16b.avif)](../../manual/sounds/drums-hr16b.webm)

The Alesis HR-16:B's sound board, run from its own sample ROMs on lemus's model of the unit (AGPL-3.0). `+ TAB`,
then HR-16:B under DRUM MACHINES, puts it on a tab of its own: sixteen tracks, one for each pad, and two stereo
strips on the mixer, OUT 1 and OUT 2.

**It needs ROMs, which are not in the repository**: [rom/README.md](../../../brain/src/DRUMS/HR16B/rom/README.md).

| Part | Where |
|---|---|
| The cell: hits to the voices, the voices, the levels, the meters | [main.cpp](../../../brain/src/DRUMS/HR16B/main.cpp) |
| What it says it is; the sounds | [Describe.hpp](../../../brain/src/DRUMS/HR16B/Describe.hpp) |
| A board's own rate to the core's, hits on their sample, rest | [BoardPlayer.hpp](../../../brain/src/CELLS/runtime/BoardPlayer.hpp) |
| The unit's chip, DAC and filters | [upstream](../../../brain/src/DRUMS/HR16B/upstream/VERSION.txt) |
| The panel, on the neon kit | [panel.lua](../../../brain/src/DRUMS/HR16B/panel.lua), [neon.lua](../../../brain/src/CELLS/runtime/neon.lua) |
| Every drum machine's sounds, notes and outputs | [DrumMachines.hpp](../../../brain/src/DRUMS/DrumMachines.hpp) |
| Tests | [test_hr16b.cpp](../../../brain/test/test_hr16b.cpp), [BoardRig.hpp](../../../brain/test/BoardRig.hpp); its tracks and strips in [test_session.cpp](../../../brain/test/test_session.cpp) and [test_mixer.cpp](../../../brain/test/test_mixer.cpp) |

## The panel

- The sixteen pads as the unit has them. A tap picks one and plays it; it glows when it is hit.
- Of the picked pad: its sound (any of the ROM's 47: drag the strip or tap + and -), OUT 1 or OUT 2, TUNE (the unit's
  32 steps, from an octave down to not quite one up), PAN (its seven places) and LEVEL. TRIM is all of it.
- As it comes it is the unit's first kit, all of it on OUT 1. Set a pad to OUT 2 to have it on a strip of its own.
- The three hats share a voice, as in the unit's first kit, so they cut each other.
- Velocity goes by the firmware's own curve: up to 24 dB down, in steps of three quarters of a dB.


## What is the unit's and what is not

The voices are the chip's to the bit (the test plays both), the DAC and the filters after it lemus's circuit. The
unit's processor is not run: a hit starts its voice on its own sample with what the firmware would have sent.
Its sequencer, memories and MIDI are Twonk's. A step's PITCH, DECAY, CUT and RESO work as on
[the 707](tr707.md): for that hit, on its voice; without them it plays as the unit does.

## What it costs

About a tenth of one of the brain's cores with a busy pattern (10 % measured on 2026-12-24), 0.3 % at rest:
once its voices and filters have died away the cell gives plain silence.
