#pragma once

/// @file cell/AcousticDrums.hpp
/// @brief The drums of the ACOUSTIC model (cells/acousticdrum), as measured on a real kit: shared by
///        the cell, which plays them, and the core, which names and draws them.

namespace acoustic {

constexpr int modeCount = 64;   ///< a drum's ringing modes
constexpr int bandCount = 16;   ///< its noise, in bands
constexpr int layerCount = 3;   ///< measured at a soft, a middle and a hard hit

/// @brief One damped sine: level x exp(-6.9 t / t60) x cos(2 pi f t + phase).
struct Mode {
    float f, t60, phase;
    float level[layerCount];
};

/// @brief One band of noise: a quick part (the stroke) and a slow one (the wires, the wash).
struct Band {
    float f, quick, slow;            ///< Hz, and each part's time to -60 dB
    float stroke[layerCount], wash[layerCount];   ///< their levels, RMS
};

/// @brief A drum. Its levels make a hit of any layer peak near 1.
struct Drum {
    const char* name;
    float bend[layerCount];   ///< how far above its pitch it starts (0.1: a tenth)
    float bendTime;           ///< the time constant of the fall, seconds
    Mode modes[modeCount];    ///< by frequency
    Band bands[bandCount];
};

inline constexpr Drum drums[] = {
#include "cell/AcousticDrums.inc"
};
constexpr int drumCount = static_cast<int>(sizeof drums / sizeof drums[0]);
constexpr int firstCymbal = 8;   ///< from here on metal: TUNE and SIZE move the noise with the modes
static_assert(drumCount == 13);

}  // namespace acoustic
