/// @file
/// @brief Pin maps for the boards the prophet (Prophet VS) firmware builds for; CMake's
/// PROPHET_BOARD picks one (CMakeLists.txt).
///
/// BCK and LRCK must be an adjacent pair (PIO side-set), LRCK = BCK + 1.
#pragma once

#if defined(PROPHET_BOARD_WAVESHARE_LCD28)
#define PROPHET_HAS_PANEL 1      ///< the touch panel (src/Panel.cpp) is built in
#else
#define PROPHET_HAS_PANEL 0
#endif

namespace prophet::board {

#if defined(PROPHET_BOARD_WAVESHARE_LCD28)
/// Waveshare RP2350-Touch-LCD-2.8 (RP2350A, 16 MB flash): the module's board since it took
/// over the mangler's. Its own PCM5101A DAC is wired to GP2-4 and drives the APA2068 amp
/// (J6, L and R as VOLP/VOLN and VORP/VORN; for a line level into the mixer take the DAC's
/// output before the amp, or the amp's output through a divider). The 2.8" ST7789 screen and
/// CST328 touch are the panel (src/Panel.cpp, on core 1).
inline constexpr unsigned pinI2sDin = 4;     ///< PCM5101A DIN
inline constexpr unsigned pinI2sBck = 2;     ///< PCM5101A BCK
inline constexpr unsigned pinI2sLrck = 3;    ///< PCM5101A LRCK (must be BCK + 1)
inline constexpr int pinLed = -1;            ///< no user LED (GP25 is the battery key's input)
inline constexpr int pinBatEn = 26;          ///< held high, or the board turns off on battery
#else
/// Pimoroni Pico Plus 2 = RP2350B + 16 MB flash + 8 MB PSRAM (unused here) with a PCM5102
/// module, the module's first board. The I2S pins are the ones PicoVintageSynthCollection's own
/// board uses (GP26/27/28, header pins 31/32/34), so its wiring notes apply.
///
/// PCM5102 module: VIN 3V3 or 5V (pin 36 / 40), GND, BCK -> GP27, DIN -> GP26, LCK -> GP28,
/// SCK to GND (the DAC runs its PLL off BCK), FMT low (I2S), XSMT high (not muted), FLT and
/// DEMP low.
inline constexpr unsigned pinI2sDin = 26;    ///< PCM5102 DIN
inline constexpr unsigned pinI2sBck = 27;    ///< PCM5102 BCK
inline constexpr unsigned pinI2sLrck = 28;   ///< PCM5102 LRCK (must be BCK + 1)
inline constexpr int pinLed = 25;            ///< the board's user LED, lit when high
inline constexpr int pinBatEn = -1;
#endif

static_assert(pinI2sLrck == pinI2sBck + 1, "the PIO program side-sets BCK and LRCK as a pair");

}  // namespace prophet::board
