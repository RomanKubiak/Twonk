/// @file
/// @brief Low-frequency oscillator.
#pragma once

#include "Patch.hpp"

namespace evolver {

/// @brief One LFO, free-running or reset by a note.
class Lfo {
public:
    /// @brief Prepare the LFO for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Recompute the phase increment from @p patch.
    /// @param patch the LFO's settings.
    void configure(const LfoPatch& patch);
    /// @brief A new rate, keeping the phase (frequency modulation).
    void setRate(float hz) { increment = hz / fs; }

    /// @brief Restart the waveform from the top.
    void retrigger();

    /// @brief Advance by @p frames samples and read the output.
    /// @param frames how many samples have passed.
    /// @return the LFO's output, -1..1.
    /// @note Called once per control block rather than per sample: an LFO has
    ///       nothing to say between control updates.
    float advance(int frames);

private:
    float fs = 44100.0f;
    float phase = 0.0f;         ///< 0..1
    float increment = 0.0f;     ///< turns per sample
    LfoWave wave = LfoWave::triangle;
    unsigned seed = 0x3157u;    ///< for the random shape
    float held = 0.0f;          ///< the random shape's current value
};

}  // namespace evolver
