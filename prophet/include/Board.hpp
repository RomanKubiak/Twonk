/// @file
/// @brief Pimoroni Pico Plus 2 pin map for the prophet (Prophet VS) module.
///
/// Pico Plus 2 = RP2350B + 16 MB flash + 8 MB PSRAM (unused here) in the Pico 2 footprint. Only
/// three GPIO drive the PCM5102 DAC; everything else arrives over USB-MIDI from the core. The
/// I2S pins are the ones PicoVintageSynthCollection's own board uses (GP26/27/28, header pins
/// 31/32/34), so its wiring notes apply. BCK and LRCK must be an adjacent pair (PIO side-set),
/// LRCK = BCK + 1.
///
/// PCM5102 module: VIN 3V3 or 5V (pin 36 / 40), GND, BCK -> GP27, DIN -> GP26, LCK -> GP28,
/// SCK to GND (the DAC runs its PLL off BCK), FMT low (I2S), XSMT high (not muted), FLT and
/// DEMP low.
#pragma once

namespace prophet::board {

inline constexpr unsigned pinI2sDin = 26;    ///< PCM5102 DIN
inline constexpr unsigned pinI2sBck = 27;    ///< PCM5102 BCK
inline constexpr unsigned pinI2sLrck = 28;   ///< PCM5102 LRCK (must be BCK + 1)
inline constexpr unsigned pinLed = 25;       ///< the board's user LED, lit when high

static_assert(pinI2sLrck == pinI2sBck + 1, "the PIO program side-sets BCK and LRCK as a pair");

}  // namespace prophet::board
