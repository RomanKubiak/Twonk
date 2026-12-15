# wasp: the WASP

The ACID page's EDP Wasp ([Wasp.hpp](../../../brain/include/Wasp.hpp),
[Wasp.cpp](../../../brain/src/Wasp.cpp)) in a process of its own:
[main.cpp](../../../brain/cells/wasp/main.cpp). It is one of the [instrument cells](../cells.md#instruments-abi-10): started while the synth is on,
its panel, parameters, MIDI destination and mixer track the core's.

- Parameters `wasp.1.*`, MIDI OUT destination WASP (any channel), mixer track WASP.
- Takes notes and the pitch wheel (a semitone each way).
