/// @file
/// @brief The four-pole highpass that sits either side of the lowpass.
#pragma once

namespace evolver {

/// @brief A four-pole highpass: two state-variable sections, each with the same Q.
///
/// The unit's is digital and rings a little near its corner - Q 0.85 set still, and once any
/// modulation moves it more so at low corners, where it lifts the harmonics just above by up to
/// 7 dB (tools/compare hp_lift, hp_lift2, runs 86 - 87). State-variable sections stay well
/// behaved when the corner moves every block. One per channel, the pair controlled in tandem.
///
/// Where it sits is part of its setting on the hardware: ahead of the analog
/// lowpass, where it reaches only the external input, the digital oscillators
/// and the noise, or after the lowpass and the amplifier, before the delay.
class Highpass {
public:
    /// @brief Prepare the filter for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Set the corner.
    /// @param cutoffHz corner frequency; at or below zero the filter is out of
    ///        the way and @ref process returns its input untouched.
    /// @param q each section's Q (0.707 a Butterworth pair would be flat-ish; more rings).
    void setCutoff(float cutoffHz, float q = 0.85f);

    /// @brief Advance one sample.
    /// @param in the input sample.
    /// @return the filtered sample.
    float process(float in);

private:
    /// @brief One two-pole state-variable section's two integrator states.
    struct Section {
        float ic1 = 0.0f;
        float ic2 = 0.0f;
    };

    float fs = 44100.0f;
    float k = 1.0f;             ///< 1 / Q
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f;
    bool bypass = true;
    Section section[2];   ///< four poles, as the manual has it
};

}  // namespace evolver
