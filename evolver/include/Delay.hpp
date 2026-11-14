/// @file
/// @brief The stereo delay line.
#pragma once

#include <cstddef>

namespace evolver {

/// @brief A stereo delay whose memory the caller provides.
///
/// The buffer is passed in rather than allocated because where it lives is a
/// board decision, not a DSP one: a short line fits in the Teensy's own RAM,
/// and a long one wants the PSRAM that may be fitted later. Nothing here
/// allocates, so the audio callback never waits on a heap.
class Delay {
public:
    /// @brief Point the delay at its memory.
    /// @param left buffer of @p frames samples for the left channel.
    /// @param right buffer of @p frames samples for the right channel.
    /// @param frames how long each buffer is, which sets the longest delay.
    /// @param fs sample rate in Hz.
    /// @note The buffers must outlive the delay and are cleared here.
    void init(float* left, float* right, std::size_t frames, float fs);

    /// @brief Set the delay time and feedback.
    /// @param seconds delay time; clamped to what the buffer holds.
    /// @param feedback 0..1.1; above 1 the line grows rather than decays.
    void set(float seconds, float feedback);

    /// @brief Run one block through the line, fully wet.
    /// @param[in,out] left the left channel, replaced by the delayed signal.
    /// @param[in,out] right the right channel, replaced likewise.
    /// @param frames how many samples.
    /// @note Does nothing until @ref init has been given memory.
    void processBlock(float* left, float* right, int frames);

    /// @brief Whether the line has emptied.
    /// @return true when nothing is left to hear, so the caller may skip it.
    /// @warning Skipping a delay freezes its write head while real time runs
    ///          on, which leaves the line holding audio that no longer lines up
    ///          with anything. Clear it on the way in or keep calling it.
    bool idle() const { return quiet >= length; }

private:
    float* bufferLeft = nullptr;
    float* bufferRight = nullptr;
    std::size_t length = 0;     ///< frames per channel
    std::size_t write = 0;      ///< where the next sample goes
    std::size_t quiet = 0;      ///< samples since anything was written
    float fs = 44100.0f;
    float delaySamples = 0.0f;
    float feedbackAmount = 0.0f;
};

}  // namespace evolver
