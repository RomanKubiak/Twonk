# pif: the PIF

The ACID page's PIF ([Pif.hpp](../../../brain/src/ACID/Pif.hpp),
[Pif.cpp](../../../brain/src/ACID/Pif.cpp)) in a process of its own:
[main.cpp](../../../brain/cells/pif/main.cpp). It is one of the [instrument cells](../cells.md#instruments-abi-10): started while the synth is there and on,
its panel, parameters, MIDI destination and mixer track the core's.

- Up to four, added and removed on the ACID page: parameters `pif.1.*` to `pif.4.*`, each with a MIDI OUT
  destination (any channel) and a mixer track, PIF, PIF 2...
- Takes notes only; the instrument had no bend.
