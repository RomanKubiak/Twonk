# wasp: the WASP

[![Listen: WASP, its dirty filter at work](../../manual/sounds/acid-wasp.avif)](../../manual/sounds/acid-wasp.webm)

The ACID page's EDP Wasp ([Wasp.hpp](../../../brain/src/ACID/WASP/Wasp.hpp),
[Wasp.cpp](../../../brain/src/ACID/WASP/Wasp.cpp)) in a process of its own:
[main.cpp](../../../brain/src/ACID/WASP/main.cpp). It is one of the [instrument cells](../cells.md#instruments-abi-10): started while the synth is there and on,
its panel, parameters, MIDI destination and mixer track the core's.

- Up to four, added and removed on the ACID page: parameters `wasp.1.*` to `wasp.4.*`, each with a MIDI OUT
  destination (any channel) and a mixer track, WASP, WASP 2...
- Takes notes and the pitch wheel (a semitone each way).
