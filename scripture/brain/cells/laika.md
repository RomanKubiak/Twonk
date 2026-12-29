# laika: the LAIKA

[![Listen: LAIKA, a sequence, then sample and hold in the filter](../../manual/sounds/acid-laika.avif)](../../manual/sounds/acid-laika.webm)

The ACID page's Laika ([Laika.hpp](../../../brain/src/ACID/LAIKA/Laika.hpp),
[Laika.cpp](../../../brain/src/ACID/LAIKA/Laika.cpp)) in a process of its own:
[main.cpp](../../../brain/src/ACID/LAIKA/main.cpp). It is one of the [instrument cells](../cells.md#instruments-abi-10): started while the synth is there and on,
its panel, parameters, MIDI destination and mixer track the core's.

- Up to four, added and removed on the ACID page: parameters `laika.1.*` to `laika.4.*`, each with a MIDI OUT
  destination (any channel) and a mixer track, LAIKA, LAIKA 2...
- Takes notes and the pitch wheel (two semitones each way).
