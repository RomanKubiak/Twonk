/// @file
/// @brief The analog oscillator pair (3 and 4).
#pragma once

#include "Patch.hpp"

namespace evolver {

/// @brief A band-limited analog-style oscillator with hard sync.
///
/// Oscillators 3 and 4 on the hardware are analog, so what matters here is that
/// the edges are band-limited rather than that the waveform is mathematically
/// pure. PolyBLEP corrects the discontinuities, which is cheap and good enough
/// well past where the Evolver's own oscillators stop being clean.
class Osc {
public:
    /// @brief Prepare the oscillator for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Advance one sample.
    /// @param increment phase increment per sample, in turns.
    /// @param wave which waveform to produce.
    /// @param pulseWidth pulse width 0.05..0.95, used by @ref AnalogWave::pulse.
    /// @return a sample in [-1, 1].
    float render(float increment, AnalogWave wave, float pulseWidth);

    /// @brief Reset this oscillator because its master wrapped.
    /// @param master the oscillator to sync to.
    void syncFrom(const Osc& master);

    /// @brief Whether the phase wrapped on the last @ref render.
    /// @return true if it did, which is what a synced oscillator watches.
    bool justWrapped() const { return wrapped; }

private:
    /// @brief The PolyBLEP correction at a discontinuity.
    /// @param t phase distance from the edge, in turns.
    /// @param increment phase increment per sample.
    /// @return the correction to add.
    static float blep(float t, float increment);

    float fs = 44100.0f;
    float phase = 0.0f;         ///< 0..1
    bool wrapped = false;       ///< set on the sample the phase wrapped
    float triState = 0.0f;      ///< integrator state for the triangle
};

}  // namespace evolver
