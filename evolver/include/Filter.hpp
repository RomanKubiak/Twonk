/// @file
/// @brief The Curtis-style lowpass, one per channel.
#pragma once

#include "Patch.hpp"

#include <cstdint>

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
/// The part is a PA397: a stereo dual filter Doug Curtis made at OnChip
/// Systems on the CEM3396 / CEM3389 topology, so one package carries both
/// channels. The lineage is worth knowing because the CEM3396 is itself a
/// switchable two or four pole lowpass, which is where the Evolver's twelve
/// and twenty-four decibel settings come from rather than from anything built
/// around the chip.
///
/// @note This is still a plausible OTA cascade and not a model of the PA397.
///       What it would take to do better is set out in the README.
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
    /// @brief The same with the cutoff moved @p octaves this sample (Filter Audio Mod).
    float process(float in, float octaves);

private:
    float fs = 44100.0f;
    float g = 0.5f;             ///< one-pole gain G = tan(pi fc / fs) / (1 + tan(...))
    float beta = 0.5f;          ///< 1 / (1 + tan(pi fc / fs)): how much of a section's state reaches its output
    float warped = 1.0f;        ///< tan(pi fc / fs), for the audio-rate cutoff
    float maxWarped = 1.0f;     ///< tan at the highest cutoff it allows
    float k = 0.0f;             ///< feedback depth
    float normalise = 1.0f;     ///< make-up for what the feedback takes away
    bool fourPole = true;
    std::uint32_t noise = 22222u;   ///< the noise floor's generator
    float stage[4] = {0.0f, 0.0f, 0.0f, 0.0f};
};

}  // namespace evolver
