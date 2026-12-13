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

    /// @brief This oscillator's pulse output from the last @ref render, whatever
    /// waveform was selected.
    ///
    /// The Odyssey's ring modulator is a CMOS gate across the two VCOs' square
    /// outputs, not a four-quadrant multiplier across whatever the waveform
    /// switches are set to - so the pulse is always there to be taken, even when
    /// the VCO is set to saw, triangle or sine.
    float pulseOut() const { return lastPulse; }
    /// @brief Its saw now, -1..1: what the sample & hold reads off it.
    float sawOut() const { return 2.0f * phase - 1.0f; }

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
    float lastPulse = 0.0f;     ///< the pulse output of the last render, for the ring mod
};

}  // namespace odyssey
