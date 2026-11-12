/// @file
/// @brief Band-limited oscillator (PolyBLEP) for the VCOs and the sub.
#pragma once

#include "Patch.hpp"

namespace odyssey {

/// @brief One oscillator producing saw / pulse / triangle / sine, with hard-sync.
///
/// The Odyssey morphs each VCO between saw and pulse; @ref render takes a
/// per-sample pitch and pulse width so the mod matrix can drive both at audio
/// rate.
class Osc {
public:
    /// @brief Prepare the oscillator for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Advance one sample.
    /// @param hz oscillator frequency.
    /// @param wave base waveform.
    /// @param mix saw<->pulse blend (0 = saw, 1 = pulse) for the generic VCO.
    /// @param pw pulse width 0.05..0.95.
    /// @return a sample in [-1, 1].
    float render(float hz, OscWave wave, float mix, float pw);

    /// @brief A plain band-limited square (used by the sub oscillator).
    /// @param hz oscillator frequency.
    /// @return a sample in [-1, 1].
    float square(float hz);

    /// @brief Hard-sync this oscillator to a master that wrapped this sample.
    /// @param master the oscillator to sync to.
    void syncFrom(const Osc& master);

private:
    float advance(float hz);

    float phase = 0.0f;         ///< 0..1
    float fs = 48000.0f;        ///< sample rate
    bool wrapped = false;       ///< set the sample the phase wrapped
};

}  // namespace odyssey
