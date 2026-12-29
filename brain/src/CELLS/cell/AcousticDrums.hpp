#pragma once

/// @file cell/AcousticDrums.hpp
/// @brief The drums of the ACOUSTIC model (src/DRUMS/ACOUSTICDRUM), as measured on a real kit: shared by
///        the cell, which plays them, and the core, which names and draws them.

namespace acoustic {

constexpr int modeCount = 64;   ///< a drum's ringing modes
constexpr int bandCount = 16;   ///< its noise, in bands
constexpr int layerCount = 3;   ///< measured at a soft, a middle and a hard hit

/// @brief One damped sine: level x exp(-6.9 t / t60) x cos(2 pi f t + phase).
struct Mode {
    /// Its frequency in Hz, its time to -60 dB in seconds ...
    float f, t60, phase;   ///< ... and its phase at the stroke, in radians.
    float level[layerCount];   ///< Linear, by layer (soft to hard).
};

/// @brief One band of noise: a quick part (the stroke) and a slow one (the wires, the wash).
struct Band {
    float f, quick, slow;            ///< Its centre in Hz, and each part's time to -60 dB in seconds.
    /// The quick part's level by layer (linear, RMS) ...
    float stroke[layerCount], wash[layerCount];   ///< ... and the slow part's.
};

/// @brief A drum. Its levels make a hit of any layer peak near 1.
struct Drum {
    const char* name;   ///< As the DRUM choice shows it.
    float bend[layerCount];   ///< how far above its pitch it starts (0.1: a tenth)
    float bendTime;           ///< the time constant of the fall, seconds
    Mode modes[modeCount];    ///< by frequency
    Band bands[bandCount];   ///< By frequency.
};

/// @brief The kit, in the order of the DRUM choice: skins and wood first, from @ref firstCymbal on metal.
inline constexpr Drum drums[] = {
#include "cell/AcousticDrums.inc"
};
constexpr int drumCount = static_cast<int>(sizeof drums / sizeof drums[0]);   ///< How many drums the kit has.
constexpr int firstCymbal = 8;   ///< from here on metal: TUNE and SIZE move the noise with the modes
static_assert(drumCount == 13);

}  // namespace acoustic
