/// @file
/// @brief The Curtis-style lowpass, one per channel.
#pragma once

#include "Patch.hpp"

namespace evolver {

/// @brief A twenty-four decibel lowpass that can be tapped at twelve instead.
///
/// The Evolver puts one analog Curtis lowpass on each side of its stereo path,
/// switchable between twelve and twenty-four decibels an octave and fully
/// resonant. The cascade here is four one-pole sections inside a feedback loop
/// with the nonlinearity in the loop rather than on the output, which is what
/// lets the twenty-four decibel setting sing on its own while twelve cannot:
/// two sections never reach the half turn of phase the loop needs.
///
/// @note This is a plausible OTA cascade, not a model of the Curtis part. What
///       it would take to do better is set out in the README.
class Filter {
public:
    /// @brief Prepare the filter for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Recompute the coefficients.
    /// @param cutoffHz corner frequency.
    /// @param resonance 0..1; at twenty-four decibels the top oscillates.
    /// @param poles whether to tap two sections or four.
    /// @note Control rate only: there is a transcendental in here.
    void setCoeffs(float cutoffHz, float resonance, FilterPoles poles);

    /// @brief Advance one sample.
    /// @param in the input sample.
    /// @return the filtered sample.
    float process(float in);

private:
    float fs = 44100.0f;
    float g = 0.5f;             ///< one-pole coefficient
    float k = 0.0f;             ///< feedback depth
    float normalise = 1.0f;     ///< make-up for what the feedback takes away
    bool fourPole = true;
    float stage[4] = {0.0f, 0.0f, 0.0f, 0.0f};
};

}  // namespace evolver
