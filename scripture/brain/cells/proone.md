# proone: the PRO-ONE

The ACID page's Pro-One ([ProOne.hpp](../../../brain/include/ProOne.hpp),
[ProOne.cpp](../../../brain/src/ProOne.cpp)) in a process of its own:
[main.cpp](../../../brain/cells/proone/main.cpp). It is one of the [instrument cells](../cells.md#instruments-abi-10): started while the synth is there and on,
its panel, parameters, MIDI destination and mixer track the core's.

- Up to four, added and removed on the ACID page: parameters `proone.1.*` to `proone.4.*`, each with a MIDI OUT
  destination (any channel) and a mixer track, PRO-ONE, PRO-ONE 2...
- Takes notes, the pitch wheel (a fifth each way), and the mod wheel as its WHEEL parameter.
- Its clock follows the transport each block carries, when its LFO/CLOCK is set to TEMPO.
- The 40-note sequencer memory: recorded in the cell, kept in `proone.1.seq1`, `seq2` and
  `mem1` - `mem40`, and given back to a cell that starts again. Only a set from the core (a session
  loaded) replaces it.
