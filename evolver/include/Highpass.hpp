/// @file
/// @brief The two-pole highpass that sits either side of the lowpass.
#pragma once

namespace evolver {

/// @brief A two-pole, non-resonant highpass.
///
/// Two cascaded one-pole sections and no feedback around them, so it tilts the
/// bottom away without ever ringing. There is one per channel and the pair is
/// controlled in tandem, which is why this class knows nothing about stereo.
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
    void setCutoff(float cutoffHz);

    /// @brief Advance one sample.
    /// @param in the input sample.
    /// @return the filtered sample.
    float process(float in);

private:
    /// @brief One of the two one-pole sections.
    struct Section {
        float lastIn = 0.0f;
        float lastOut = 0.0f;
    };

    float fs = 44100.0f;
    float gain = 1.0f;          ///< numerator coefficient
    float pole = 0.0f;          ///< feedback coefficient
    bool bypass = true;
    Section section[4];   ///< four poles, as the manual has it
};

}  // namespace evolver
