#pragma once

#include <cstddef>

/// @file Compressor.hpp
/// @brief The compressor: the channel strip's (in the core, Effects.hpp) and the COMP cell's
///        (src/MIXER/COMP), one source for both.

namespace fx {

/// @brief The compressor's values, each in [0, 1], in this order.
enum CompValue { compThreshold, compRatio, compAttack, compRelease, compMakeup, compMix, compValueCount };

/// @brief A feed-forward compressor, stereo linked, built to go as far as limiting and crushing.
///
/// Peak detection, a hard knee and attack/release smoothing in the dB domain. Threshold -60..0 dB,
/// ratio 1:1 to infinity, attack from instant to 100 ms, release 5 ms to 2 s, makeup up to +40 dB
/// and a dry/wet mix for parallel compression.
class Compressor {
public:
    /// @brief The rate in Hz the attack and release times are counted at. Audio thread, or before it runs.
    void setSampleRate(float rate) { sampleRate = rate; }
    /// @brief Forget the gain reduction reached: the next block starts from none.
    void reset() { smoothed = 0.0f; }
    /// @brief Compress a block with the @c compValueCount values (each 0..1, @ref CompValue's order).
    ///        @p key: what the detector
    ///        hears instead of the signal (a sidechain, one channel), or null for the signal.
    /// @return the most gain reduction in the block, in dB (>= 0).
    float process(float* left, float* right, unsigned int frames, const float* values, const float* key = nullptr);

private:
    float smoothed = 0.0f;  ///< Smoothed gain change in dB (<= 0).
    float sampleRate = 48000.0f;
};

/// @brief The defaults.
constexpr float compDefaults[compValueCount] = {0.7f, 0.5f, 0.3f, 0.4f, 0.0f, 1.0f};
/// @brief Value @p value of compressor value @p which as short text ("-18dB", "4.0:1", "12ms").
void compText(int which, float value, char* out, std::size_t size);

}  // namespace fx
