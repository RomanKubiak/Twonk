/// @file
/// @brief Waveshare Core2350B pin map for the odyssey synth.
///
/// Core2350B = RP2350B (QFN-80, 48 GPIO) + 8 MB QSPI PSRAM + 16 MB flash, native
/// USB. Only three GPIO drive the PCM5102; all control arrives over USB. BCK and
/// LRCK must be an adjacent pair (PIO side-set), with LRCK = BCK + 1. GP2/3/4 are
/// low, free, and clear of the HSTX block (GP12-19).
/// Pinout: https://www.waveshare.com/wiki/Core2350B0 (scripture/limbs/odyssey/pcm5102-wiring.svg).
#pragma once

namespace odyssey::board {

inline constexpr unsigned pinI2sBck = 2;    ///< PCM5102 BCK
inline constexpr unsigned pinI2sLrck = 3;   ///< PCM5102 LRCK (must be BCK + 1)
inline constexpr unsigned pinI2sDin = 4;    ///< PCM5102 DIN

inline constexpr unsigned pinPsramCs = 47;  ///< 8 MB PSRAM chip-select (QMI CS1)
/// The board's red user LED: GP39 -> 470R -> LED -> GND (Core2350B schematic, LED1/R10),
/// so it lights when the pin is high.
inline constexpr unsigned pinLed = 39;
inline constexpr unsigned psramXipBase = 0x11000000u;  ///< PSRAM XIP window base

}  // namespace odyssey::board
