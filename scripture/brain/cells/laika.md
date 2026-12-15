# laika: the LAIKA

The ACID page's Laika ([Laika.hpp](../../../brain/include/Laika.hpp),
[Laika.cpp](../../../brain/src/Laika.cpp)) in a process of its own:
[main.cpp](../../../brain/cells/laika/main.cpp). It is one of the [instrument cells](../cells.md#instruments-abi-10): started while the synth is on,
its panel, parameters, MIDI destination and mixer track the core's.

- Parameters `laika.1.*`, MIDI OUT destination LAIKA (any channel), mixer track LAIKA.
- Takes notes and the pitch wheel (two semitones each way).
