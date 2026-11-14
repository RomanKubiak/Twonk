/// @file
/// @brief The two distortions and the hack.
#pragma once

#include <cstdint>

namespace evolver {

/// @brief Where the distortion sits in the chain.
///
/// The hardware's one distortion parameter runs 0 - 199 and chooses both the
/// amount and the position: i00 - i99 puts it before the analog filter, where
/// it reaches only the external input, the digital oscillators and the noise;
/// o00 - o99 puts it after the filter and the amplifier, before the delay.
enum class DistortionPlace : std::uint8_t {
    beforeFilter = 0,
    afterAmplifier,
};

/// @brief Diode clipping, which is what the output distortion is.
///
/// The curve is the one measured for an anti-parallel silicon pair shunting to
/// ground through a series resistor - swept in ngspice for the other synth in
/// this repository and fitted there to 16 mV over 0 - 6 V. It is reused rather
/// than re-derived because the circuit is the same one: two diodes across the
/// signal. The square root is a single instruction on this core.
class Distortion {
public:
    /// @brief Set the amount.
    /// @param amount 0..1; zero passes the signal through untouched.
    void set(float amount);

    /// @brief Shape one sample.
    /// @param in the input sample.
    /// @return the distorted sample.
    float process(float in) const;

private:
    float drive = 1.0f;         ///< gain into the diodes
    float makeUp = 1.0f;        ///< what brings the level back afterwards
    bool bypass = true;
};

/// @brief The "hack": trashing the signal, quite rudely.
///
/// The hardware offers this on the input and on the output, both 0 - 14, and
/// describes it only as trashing the signal. Fifteen steps of something that
/// coarse is almost certainly bit depth, so that is what this is - a guess,
/// and marked as one until it is put beside the real thing.
class Hack {
public:
    /// @brief Set the amount.
    /// @param steps 0 - 14, as the hardware counts it; 0 is off.
    void set(int steps);

    /// @brief Trash one sample.
    /// @param in the input sample.
    /// @return the trashed sample.
    float process(float in) const;

private:
    float quantum = 0.0f;       ///< step size; zero means off
    float inverse = 0.0f;       ///< 1 / quantum, so the hot path has no divide
};

}  // namespace evolver
