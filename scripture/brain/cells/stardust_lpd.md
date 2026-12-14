# stardust_lpd: the STARDUST insert

The STARDUST insert type runs through this cell (see [cells.md](../cells.md)). It replaces the
old path through a Windows laptop running the Stardust VST over the core's USB gadget; that
path, the gadget and `limbs/stardust/` were removed on 2026-12-13.

| Part | Where |
|---|---|
| The cell | [brain/cells/stardust_lpd/main.cpp](../../../brain/cells/stardust_lpd/main.cpp) |
| The sound: `stardust::Core`, unchanged | [brain/cells/stardust_lpd/StardustCore.h](../../../brain/cells/stardust_lpd/StardustCore.h), [LICENSE](../../../brain/cells/stardust_lpd/LICENSE) |
| The core's side: a cell per STARDUST slot | [brain/include/CellRack.hpp](../../../brain/include/CellRack.hpp), [brain/src/CellRack.cpp](../../../brain/src/CellRack.cpp) |
| Its panel, carried in the program ([Panels](../cells.md#panels)) | [panel.json](../../../brain/cells/stardust_lpd/panel.json), [panel.lua](../../../brain/cells/stardust_lpd/panel.lua) |

## The emulation

`StardustCore.h` is koswir's emulation of **Stardust 1.5.1** (2005), the free mastering plugin by
Arguru (Juan Antonio Arguelles Rius): MIT, © 2026 koswir, written with Claude. Its maths was read
from the original DLL and rewritten, with none of the original's code or graphics. Against the
original's audio function, run in a CPU emulator, the difference was below -99 dB in 26
settings and -130 dB for the default program.

Signal flow: 20 Hz highpass, bass enhancer (phase rotator, peak EQ 50-150 Hz), treble enhancer
(phase rotator, peak EQ 10-15 kHz), stereo enhancer, 8-band compressor, wideband compressor.
Quirks of the original, kept on purpose (do not "fix" them in the core):

- The compressors listen to the **quieter** channel, `min(|L|, |R|)`: a sound on one side only
  is not compressed.
- A threshold of 0.00 dB means the compressor does nothing. In the default program ("Pumping
  House") the multiband is idle until its THRESH comes down.
- Attack and release times also depend on the threshold.
- There is no limiter or clipper at the output: with high gains it goes far above 0 dB.

The rest of koswir's package (an Akai MPC wrapper, an Ornament & Crime version, skins) is not
in the repo; only the core and its license are.

## Slots and parameters

- Each STARDUST insert has a cell of its own, started when STARDUST is picked for the slot and
  stopped when the slot's effect changes. There is no UNIT any more: the four shared units of
  the laptop days are gone, and so are their global `stardust.*` values; sessions from then open
  with STARDUST at its defaults.
- The 22 values are the slot's: `<slot>.sd.<id>` ("track.2.fx1.sd.mb.thresh"), in the session
  with the rest, automatable like any parameter. They are registered from what the cell
  describes, once it is first ready; a session's values wait for them in the stash.
- Values are the original's knob positions, 0..1. A rotator (PHASE ROT) is an option, OFF / 2 /
  4 / 8 POLE, sent as its index; the cell gives the emulation index / 3, which its thresholds
  (0.25, 0.5, 0.75) read as the same choice.
- The panel is the program's own (panel.json): the five sections, then LEVELS. It shows the
  cell's texts, as the original formats them: "104 Hz", "12.50 kHz", "-12.00 dB", "2.50:1" or
  "LIMITER", "35.40 ms", "1.20 s"; while the cell is down, percentages. The rotators are stepped
  knobs there (the cell describes them as radio buttons, which is how a panel the core made
  would draw them), labelled PHASE as PHASE ROT does not fit a knob that narrow.
- Its Lua (panel.lua) greys a compressor's RATIO, ATTACK and RELEASE while its THRESH is at the
  top, 0.00 dB, where they change nothing.
- The slot has no values of its own (the SEND and RETURN it once had are gone): the signal goes
  into the cell and comes back at unity, and the panel takes all the room right of the type.
- LEVELS is one canvas the Lua draws: the input and output peak as a pair of meters each
  (draw.meter, captioned IN and OUT under the pair), and between them the gain reduction of the
  8 bands and the wideband (W), a bar each falling from the top in a "well", with a 6/12/18 dB
  scale, held a moment so a short duck shows. The panel gives LEVELS a width of 1.5.

## Timing and failures

By default the cell is waited for and adds no delay (a block that misses the deadline goes out
dry); set to 1 BLOCK DELAY in CONFIG > CELLS it is one block late (5.3 ms at 256 frames, 48 kHz),
whether a block was processed or, because the cell was late or down, passed dry (see
[Latency](../cells.md#latency-waited-for-or-a-block-behind)). The MOD page's routes reach its
values ([Modulation](../cells.md#modulation)). On the Pi 4 a cell
takes a small share of one core. CONFIG > CELLS lists the running cells: slot, pid, restarts,
late or missed blocks, the delay, or DOWN with the supervisor's last word, and RESTART.
