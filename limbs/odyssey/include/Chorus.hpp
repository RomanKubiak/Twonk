/// @file
/// @brief Global stereo chorus (three modulated taps spread across L/R).
#pragma once

#include <array>

#include "Config.hpp"

namespace odyssey {

/// @brief Classic tri-chorus: three modulated delay taps spread across the
/// stereo field. Fed by the per-voice chorus sends summed into a mono bus.
class Chorus {
public:
    /// @brief Prepare for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Update the chorus controls.
    /// @param rateHz LFO rate.
    /// @param depth modulation depth, 0..1.
    /// @param mix wet amount, 0..1.
    void set(float rateHz, float depth, float mix);

    /// @brief Add the wet signal for a block into @p l / @p r.
    ///
    /// The three LFOs are evaluated once per @ref controlBlock and the tap
    /// delays interpolated between: at a few Hz they are hugely oversampled
    /// per sample, and the sines were a good part of the cost.
    /// @param in the mono chorus-send bus.
    /// @param[in,out] l left output block.
    /// @param[in,out] r right output block.
    /// @param frames how many samples.
    void processBlock(const float* in, float* l, float* r, int frames);

    /// @brief Whether the line has been silent long enough to hold nothing.
    ///
    /// The engine skips the chorus entirely while this is true and no new
    /// signal is being sent, which is the normal case: the per-voice sends
    /// default to zero.
    bool idle() const { return quiet >= length; }

    /// @brief Current LFO rate (so the engine can edit one control at a time).
    float rate() const { return rateHz; }
    /// @brief Current modulation depth.
    float depthAmount() const { return depth; }
    /// @brief Current wet mix.
    float wet() const { return mix; }

private:
    static constexpr int length = 2048;     ///< ~42 ms at 48 kHz
    std::array<float, length> buf{};
    int wr = 0;
    float fs = 48000.0f;
    std::array<float, 3> lfoPhase{0.0f, 0.33f, 0.66f};
    float rateHz = 0.5f;
    float depth = 0.5f;
    float mix = 0.3f;
    int quiet = length;     ///< samples since anything non-zero was written
};

}  // namespace odyssey
