# pif: the PIF

The ACID page's PIF ([Pif.hpp](../../../brain/include/Pif.hpp),
[Pif.cpp](../../../brain/src/Pif.cpp)) in a process of its own:
[main.cpp](../../../brain/cells/pif/main.cpp). It is one of the [instrument cells](../cells.md#instruments-abi-10): started while the synth is on,
its panel, parameters, MIDI destination and mixer track the core's.

- Parameters `pif.1.*`, MIDI OUT destination PIF (any channel), mixer track PIF.
- Takes notes only; the instrument had no bend.
