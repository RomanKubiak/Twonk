/// @file
/// @brief The waveshapes dumped from a real Evolver, built into the firmware.
///
/// tools/dump_waveshapes.sh asks the attached hardware for all 128 shapes (Request Waveshape
/// Dump answers any of them, the VS ROM shapes 1 - 96 included) and saves the replies to
/// resources/Evolver_Waveshapes.syx; tools/waveshape_gen.cpp turns that file into
/// src/RomWaveshapes.cpp. A shape not in the file keeps the placeholder series.
///
/// Stored scaled to full 16 bits: the ROM shapes arrive as 12-bit two's complement (the VS's
/// resolution) and are shifted up four bits by the generator, so every shape plays at the
/// same level as a user shape.
#pragma once

#include <cstdint>

#if defined(ARDUINO)
#include <avr/pgmspace.h>   // PROGMEM: flash, read in place
#endif
#ifndef PROGMEM
#define PROGMEM
#endif

namespace evolver {

inline constexpr int romWaveshapeCount = 128;
inline constexpr int romWaveshapeLength = 128;

/// Which of the 128 shapes the dump held (1) and which keep the placeholder (0).
extern const std::uint8_t romWaveshapePresent[romWaveshapeCount];
/// The shapes, full-scale int16.
extern const std::int16_t romWaveshapes[romWaveshapeCount][romWaveshapeLength];

}  // namespace evolver
