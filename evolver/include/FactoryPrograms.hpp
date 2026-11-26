/// @file
/// @brief The DSI factory programs (Evolver OS 3.0, banks 1 - 4), built into the firmware.
///
/// Decoded from Evolver_Programs_All_3-0.syx by tools/factory_gen.cpp with the board's own
/// dump parser, so they are what the board would hold had the file been sent to it. Each
/// instance starts on bank 1 program 1; a MIDI Program Change (with Bank Select, CC 0 or 32,
/// 0 - 3) loads another. Kept in flash on the Teensy.
#pragma once

#include "Params.hpp"

#include <cstddef>
#include <cstdint>

#if defined(ARDUINO)
#include <avr/pgmspace.h>   // PROGMEM: flash, read in place (Teensy 4 maps it), not 96 KB of RAM1
#endif
#ifndef PROGMEM
#define PROGMEM   // a host build: plain const data
#endif

namespace evolver {

inline constexpr int factoryBanks = 4;
inline constexpr int factoryProgramsPerBank = 128;

extern const std::uint8_t factoryPrograms[factoryBanks][factoryProgramsPerBank][programByteCount];

/// @brief Factory program @p program (0 - 127) of bank @p bank (0 - 3), or nullptr out of range.
inline const std::uint8_t* factoryProgram(int bank, int program) {
    if (bank < 0 || bank >= factoryBanks || program < 0 || program >= factoryProgramsPerBank) return nullptr;
    return factoryPrograms[bank][program];
}

}  // namespace evolver
