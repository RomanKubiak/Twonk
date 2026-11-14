/// @file
/// @brief The Curtis-style lowpass, one per channel.
#pragma once

#include "Patch.hpp"

namespace evolver {

/// @brief A four-pole lowpass that can be tapped at two poles instead.
///
/// The Evolver puts one analog Curtis lowpass on each side of its stereo path,
/// switchable between two and four poles and self-oscillating at four. The
/// cascade here is four one-pole sections inside a feedback loop with the
/// nonlinearity in the loop rather than on the output, which is what lets the
/// four-pole setting sing on its own while the two-pole setting cannot.
class Filter {
public:
    /// @brief Prepare the filter for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Recompute the coefficients.
    /// @param cutoffHz corner frequency.
    /// @param resonance 0..1; at four poles the top of the range oscillates.
    /// @param poles whether to tap two poles or four.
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
