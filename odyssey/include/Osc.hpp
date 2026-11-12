/// @file
/// @brief Band-limited oscillator (PolyBLEP) for the VCOs and the sub.
#pragma once

#include "Patch.hpp"

namespace odyssey {

/// @brief One oscillator producing saw / pulse / triangle / sine, with hard-sync.
///
/// The Odyssey morphs each VCO between saw and pulse. @ref render takes a phase
/// increment rather than a frequency: the caller works it out once per control
/// block, so the per-sample path has no division in it.
class Osc {
public:
    /// @brief Prepare the oscillator for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Advance one sample.
    /// @param inc phase increment per sample, in turns (frequency / sample rate).
    /// @param wave base waveform.
    /// @param mix saw<->pulse blend (0 = saw, 1 = pulse) for the generic VCO.
    /// @param pw pulse width 0.05..0.95.
    /// @return a sample in [-1, 1].
    float render(float inc, OscWave wave, float mix, float pw);

    /// @brief A plain band-limited square (used by the sub oscillator).
    /// @param inc phase increment per sample, in turns.
    /// @return a sample in [-1, 1].
    float square(float inc);

    /// @brief Hard-sync this oscillator to a master that wrapped this sample.
    /// @param master the oscillator to sync to.
    void syncFrom(const Osc& master);

private:
    float advance(float inc);

    float phase = 0.0f;         ///< 0..1
    bool wrapped = false;       ///< set the sample the phase wrapped
};

}  // namespace odyssey
