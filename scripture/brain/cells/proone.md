# proone: the PRO-ONE

The ACID page's Pro-One ([ProOne.hpp](../../../brain/include/ProOne.hpp),
[ProOne.cpp](../../../brain/src/ProOne.cpp)) in a process of its own:
[main.cpp](../../../brain/cells/proone/main.cpp). It is one of the [instrument cells](../cells.md#instruments-abi-10): started while the synth is on,
its panel, parameters, MIDI destination and mixer track the core's.

- Parameters `proone.1.*`, MIDI OUT destination PRO-ONE (channel 1), mixer track PRO1-1.
- Takes notes, the pitch wheel (a fifth each way), and the mod wheel as its WHEEL parameter.
- Its clock follows the transport each block carries, when its LFO/CLOCK is set to TEMPO.
- The 40-note sequencer memory: recorded in the cell, kept in `proone.1.seq1`, `seq2` and
  `mem1` - `mem40`, and given back to a cell that starts again. Only a set from the core (a session
  loaded) replaces it.
