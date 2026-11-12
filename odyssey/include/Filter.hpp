/// @file
/// @brief VCF: 24 dB/oct resonant ladder low-pass + static high-pass.
#pragma once

#include <array>

namespace odyssey {

/// @brief ARP-4075-style transistor-ladder low-pass that self-oscillates near
/// full resonance, followed by a static 6 dB/oct high-pass.
///
/// Cutoff is supplied per sample so the mod matrix can drive it at audio rate.
class Filter {
public:
    /// @brief Prepare for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Process one sample.
    /// @param in input sample.
    /// @param cutoff cutoff frequency in Hz.
    /// @param reso resonance, 0..1.
    /// @param hpf high-pass corner in Hz (0 = bypass).
    /// @return the filtered sample.
    float process(float in, float cutoff, float reso, float hpf);

private:
    float fs = 48000.0f;
    std::array<float, 4> lp{};  ///< four cascaded one-pole states (the ladder)
    float hpPrevIn = 0.0f;
    float hpPrevOut = 0.0f;
};

}  // namespace odyssey
