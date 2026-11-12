/// @file
/// @brief Global stereo chorus (three modulated taps spread across L/R).
#pragma once

#include <array>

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

    /// @brief Add the wet signal for one sample into @p l / @p r.
    /// @param in the mono chorus-send bus.
    /// @param[in,out] l left output.
    /// @param[in,out] r right output.
    void process(float in, float& l, float& r);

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
};

}  // namespace odyssey
