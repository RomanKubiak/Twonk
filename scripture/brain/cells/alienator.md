# alienator: the ALIENATOR insert

The ALIENATOR insert type runs through this cell (see [cells.md](../cells.md)): a decimator after
the Frostwave Sonic Alienator pedal, with an LFO on the transport added. Until 2026-12-14 it ran
inside the core (`fx::Slot`) with its face drawn by `MixerView::drawAlienator`; the DSP moved
into the cell unchanged, and the face became the cell's Lua.

| Part | Where |
|---|---|
| The cell: values, LFO, meters | [brain/cells/alienator/main.cpp](../../../brain/cells/alienator/main.cpp) |
| The sound: `alien::Unit` | [brain/cells/alienator/Alienator.hpp](../../../brain/cells/alienator/Alienator.hpp), [Alienator.cpp](../../../brain/cells/alienator/Alienator.cpp) |
| Its panel, the pedal's face drawn whole ([Panels](../cells.md#panels)) | [brain/cells/alienator/panel.lua](../../../brain/cells/alienator/panel.lua) |
| Tests | [test_alienator.cpp](../../../brain/test/test_alienator.cpp) (the DSP), [test_alienator_cell.cpp](../../../brain/test/test_alienator_cell.cpp) (the cell, against the DSP on the same beat), the ALIENATOR block of [test_cellui.cpp](../../../brain/test/test_cellui.cpp) (the panel's taps) |

It describes itself as `distortion`, a stereo pair in and out, no MIDI (`alienator --describe`).

## The sound

INPUT DRIVE (0..+30 dB) into a 12-bit converter that clips softly, run at SAMPLE RATE
(100 Hz..48 kHz, a sample-and-hold with no anti-alias filter, so it aliases as the pedal does).
The 12-bit word is then mangled by MODE:

| Mode | The word |
|---|---|
| MAGNITUDE | the low bits truncated: BITS 12..1 |
| BINARY | one bit plane taken out: BITS 12 the least significant .. 1 the most |
| FOLD I..IV | past a bit's weight the bits under it are mirrored, so the wave folds back (I at bit 10, IV at bit 7); then BITS truncates |
| SWAP I | the word's two halves exchanged |
| SWAP II | its bits in reverse order |

CUTOFF and RESO are a saturating 2-pole low-pass, before or after the converter (ORIENTATION
PRE / POST); OUTPUT (-24..+12 dB) and MIX follow. How the pedal treats its bits is not published;
these are readings of the names, to be tuned against the pedal by ear.

**The rhythm.** As on the pedal, the selector's second click on a mode makes its LED blink and
the decimation rhythmic: on for the first half of each PERIOD (1/32 .. 2 BARS), off (the plain
signal, through the filter) for the second, 4 ms crossfaded. It follows the transport's beat
while it plays, and keeps the tempo on its own count while stopped.

## The LFO

| Value | |
|---|---|
| DEPTH | 0 (off) .. 1: how far it moves its target either way, in the knob's own 0..1 |
| TARGET | SAMPLE RATE, CUTOFF, BITS or INPUT DRIVE |
| SHAPE | SINE, TRI, SAW, SQUARE, S&H (a new value each cycle) |
| LENGTH | a cycle: PERIOD (the rhythm's) or 1/16 .. 4 BARS |

Its phase is the beat the block is heard at (`cell::Transport`) over LENGTH, so a 1 BAR LFO
starts each bar with the transport; stopped, it runs on at the tempo. The values are stepped
every 32 frames (0.7 ms).

## Meters

`bit.0` .. `bit.11` (1 when that bit of the word toggled since the panel last looked), `gate`
(1 while the rhythm decimates), `lfo` (the LFO, 0..1; 0 while DEPTH is 0), `in` and `out` (peak
levels).

## The panel

`panel.lua` draws the pedal's face whole (no JSON), in the tall row the mixer gives an ALIENATOR
slot:

- the six knobs (CUTOFF, RESO, INPUT DRIVE, OUTPUT, SAMPLE RATE, MIX) on blue shapes joined to
  the selector; the LFO's target knob gets a red halo that breathes with it;
- round the selector, the eight modes with their LEDs: a tap on a mode chooses it, steady; on the
  chosen one it switches steady / blinking. The chosen LED blinks with the `gate` meter;
- the knob in the middle steps like the pedal's encoder, each mode steady, then blinking, then
  the next: dragged (18 px a step) or tapped (one step);
- inside, the word's ring: bit 11 at the top, clockwise to bit 0. The bits BITS keeps are lit by
  their toggling (decaying), the rest dark; a tap sets BITS down to that bit (BINARY: takes that
  bit out). With the LFO on BITS its edge breathes;
- at the right the readout (mode, bits, STEADY or RHYTHM and its period) and ORIENTATION, its
  round button switching PRE / POST;
- the TIME column: PERIOD with a light on each of its steps, the LFO's shape over one cycle with
  its phase running through it and a dot at its value, DEPTH, TARGET, SHAPE and LENGTH.

## Sessions from before

The in-core ALIENATOR kept its values as the slot's `p1`..`p11`. The cell's are
`<slot>.al.<id>` ("pif.1.fx1.al.bits"), so a session saved before the move opens with the
cell's defaults in an ALIENATOR slot: the effect stays, its settings do not. A mod route
from before still reaches the same value: the cell's first eleven values keep the old slot
values' order (DRIVE, RATE, MODE, BITS, CUTOFF, RESO, FILTER, OUTPUT, MIX, RHYTHM, PERIOD).
The looper's region effects leave cells out.

## Latency and modulation

Like every cell it is waited for by default and adds no delay (CONFIG > CELLS: NO DELAY), as the
in-core ALIENATOR did; the MOD page's routes reach all its values, one value per block. See
[Latency](../cells.md#latency-waited-for-or-a-block-behind) and [Modulation](../cells.md#modulation).
