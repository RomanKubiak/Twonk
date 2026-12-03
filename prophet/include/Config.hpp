/// @file
/// @brief Firmware-wide constants for the prophet module.
#pragma once

#include <cstddef>
#include <cstdint>

namespace prophet {

/// Sample rate. The engine is rate independent; 44.1 kHz is what upstream measured on the
/// RP2350 (67 % peak load at eight voices, 444 MHz). The PCM5102 follows BCK.
inline constexpr std::uint32_t sampleRate = 44100;

/// Frames per I2S DMA block (1.45 ms at 44.1 kHz): two of the engine's 32-sample control steps.
inline constexpr int audioBlock = 64;

/// Blocks in the ring between the main loop, which renders, and the DMA, which plays. The main
/// loop also runs USB; the ring is what lets a long USB task or a SysEx bank (100 programs to
/// decode) pass without an underrun. Latency is at most this many blocks plus the two in flight.
inline constexpr int audioRing = 4;

/// System clock: upstream's, the one its load figures are for. Reached with the core voltage
/// raised (src/Clock.cpp).
inline constexpr std::uint32_t sysClockHz = 444000000;

/// Longest SysEx taken: a Prophet VS bank dump (F0 01 0A 64, 100 x 164 nibbles, F7).
inline constexpr std::size_t sysExMax = 16405;

/// Quiet time after the last change before programs, waves or settings go to flash (an erase
/// stops the CPU, so it also waits for silence).
inline constexpr std::uint32_t storeQuietMs = 1500;

}  // namespace prophet
