/// @file
/// @brief VCF: 24 dB/oct resonant ladder low-pass + static high-pass.
#pragma once

#include <array>

#include "Patch.hpp"

namespace odyssey {

/// @brief ARP-4075-style transistor-ladder low-pass that self-oscillates near
/// full resonance, followed by a static 6 dB/oct high-pass.
///
/// Four one-pole sections solved together with the resonance feedback (a
/// zero-delay / topology-preserving ladder), so it stays stable right up to
/// the Nyquist limit and at full resonance. The coefficients are set at the
/// control rate by @ref setCoeffs and the per-sample @ref process only runs
/// the integrators and the feedback saturation.
class Filter {
public:
    /// @brief Prepare for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Set the coefficients. Control rate.
    /// @param cutoff cutoff frequency in Hz (clamped to the stable range).
    /// @param reso resonance, 0..1 (near 1 it self-oscillates).
    /// @param hpf high-pass corner in Hz (0 = bypass).
    /// @param type which of the instrument's three filters to be.
    void setCoeffs(float cutoff, float reso, float hpf, VcfType type);

    /// @brief Process one sample with the current coefficients. Audio rate.
    /// @param in input sample.
    /// @return the filtered sample.
    float process(float in);

private:
    float fs = 48000.0f;
    float g = 0.0f;             ///< one-pole gain, g/(1+g)
    float oneMinusG = 1.0f;     ///< 1/(1+g), the state's share
    float gPow4 = 0.0f;         ///< g^4, the chain's instantaneous gain
    float k = 0.0f;             ///< resonance feedback, 0..4
    std::array<float, 4> s{};   ///< the four integrator states
    VcfType kind = VcfType::ladder;
    bool twoPole = false;       ///< run as the state-variable two-pole
    float makeUp = 1.0f;        ///< low end the resonance takes away, given back
    float svfA1 = 0.0f, svfA2 = 0.0f, svfA3 = 0.0f;   ///< two-pole integrator gains
    float resoNorm = 1.0f;      ///< 1 / (1 + k * g^poles), which the control rate knows
    bool hpOn = false;
    float hpAlpha = 0.0f;
    float hpPrevIn = 0.0f;
    float hpPrevOut = 0.0f;
};

}  // namespace odyssey
