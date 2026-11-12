/// @file
/// @brief BBD delay modelled on the Doepfer A-188-1.
#pragma once

#include <cstddef>
#include <cstdint>

namespace odyssey {

/// @brief Bucket-brigade delay with the A-188-1's raw (un-companded) character.
///
/// An anti-alias low-pass at the input, a BBD line whose clock sets the delay
/// time (it darkens and adds BBD hiss as the delay lengthens), a reconstruction
/// low-pass, and feedback. Supports stereo / ping-pong. The delay lines live in
/// the 8 MB PSRAM; if PSRAM is absent the delay disables itself.
///
/// @note Used as a global send: it runs fully wet and the engine mixes the
/// return. @see https://doepfer.de/A1881.htm
class Bbd {
public:
    /// @brief Allocate the delay lines in PSRAM.
    /// @param fs sample rate in Hz.
    /// @param maxDelaySeconds longest delay to reserve buffers for (stereo).
    /// @return true on success, false if PSRAM is unavailable (delay disabled).
    bool init(float fs, float maxDelaySeconds);

    /// @brief Update the delay controls.
    /// @param delaySeconds delay time.
    /// @param feedback feedback amount, 0..~1.1.
    /// @param stereo true for independent L/R lines with a small time offset.
    /// @param pingpong true to cross the feedback between channels.
    void set(float delaySeconds, float feedback, bool stereo, bool pingpong);

    /// @brief Process a stereo block in place (fully wet output).
    ///
    /// The delay time, filter coefficient and read-head positions only change
    /// when the controls do, so they are worked out once here rather than for
    /// every sample, and the line states stay in registers across the block.
    /// @param[in,out] l left channel block.
    /// @param[in,out] r right channel block.
    /// @param frames how many samples.
    void processBlock(float* l, float* r, int frames);

    /// @brief Whether the line has been silent long enough to hold nothing.
    ///
    /// Lets the engine skip the delay while nothing is sent to it, which is the
    /// normal case: the per-voice sends default to zero. Only true once a whole
    /// line length has passed with nothing written, so tails are never cut.
    bool idle() const { return !enabled || quiet >= len; }

    float delayTimeSeconds() const { return delaySeconds; }  ///< current delay time
    float feedbackAmount() const { return feedback; }        ///< current feedback
    bool isStereo() const { return stereo; }                 ///< stereo lines?
    bool isPingpong() const { return pingpong; }             ///< ping-pong feedback?

private:
    /// The lines are 16-bit: PSRAM bandwidth is what this effect costs, so
    /// halving the bytes halves it. A BBD's own noise floor is well above any
    /// 16-bit artefact - the hiss added here sits at about -52 dBFS, some 30 dB
    /// above the quantisation - so nothing audible is given up.
    std::int16_t* bufL = nullptr;   ///< PSRAM delay line, left
    std::int16_t* bufR = nullptr;   ///< PSRAM delay line, right
    std::size_t len = 0;        ///< samples per channel
    std::size_t wr = 0;         ///< write index
    float fs = 48000.0f;

    float delaySeconds = 0.3f;
    float feedback = 0.35f;
    bool stereo = true;
    bool pingpong = false;

    float inLpL = 0.0f, inLpR = 0.0f, outLpL = 0.0f, outLpR = 0.0f;
    unsigned noiseSeed = 0x1234u;
    std::size_t quiet = 0;      ///< samples since anything non-zero was written
    bool enabled = false;
};

}  // namespace odyssey
