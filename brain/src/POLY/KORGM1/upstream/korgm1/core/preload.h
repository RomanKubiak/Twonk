// Korg's M1 factory preload (M1preld.syx, the All Data dump Korg publishes for reloading an M1) as the
// battery RAM of a unit it was loaded into: programs, combinations, drum kits, global settings, songs.
#ifndef LEMUS_KORGM1_PRELOAD_H
#define LEMUS_KORGM1_PRELOAD_H

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace korgm1 {

// The unit's own OS takes the dump in over MIDI IN, as on the M1 (it rewrites the drum kits on the way
// in: sound numbers as pointers, tunings split), with the sound chips left out: about 19 s of the
// unit's time, 0.2 s here. EXCL on GLOBAL's MIDI FILTERING page is on for the load only, then back at
// the OS's default. The 64 KB the RAM then holds; empty if the bytes aren't that dump.
// os: 128 KB (joinOs).
std::vector<uint8_t> factoryRam(const std::vector<uint8_t> &os, const uint8_t *syx, size_t size);

} // namespace korgm1

#endif
