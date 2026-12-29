/// @file
/// @brief The multi-tap delay that follows the filters.
#pragma once

#include <cstddef>
#include <cstdint>

namespace evolver {

/// Taps the engine carries.
///
/// Three, which is what the operation manual documents - tap times and levels
/// for one, two and three, and Dt1 to Dt3 in the modulation destination table
/// with a "Delay All" alongside.
inline constexpr int delayTapCount = 3;

/// @brief A delay line with several taps, fed from after the filters.
///
/// The left and right channels are mixed into one line, which the manual is
/// explicit about, so the line is mono however many taps read it. Its output
/// is summed back after the amplifiers, and two feedback paths leave it: one
/// to its own input and one to the filter input, which is the extreme one.
class DelayLines {
public:
    /// @brief Point the delay at its memory.
    /// @param buffer at least @p frames samples.
    /// @param frames how long @p buffer is, which sets the longest delay.
    /// @param fs sample rate in Hz.
    /// @note The buffer must outlive the delay and is cleared here. Where it
    ///       lives is a board decision; nothing here allocates.
    void init(float* buffer, std::size_t frames, float fs);
    /// @brief The same on 16-bit memory, as the unit's own delay is: half the room per second,
    ///        so a second for each of two instances fits in a Teensy 4.0's internal RAM. The
    ///        line's +-2 span maps onto the full 16 bits (a step of 1/16384, about -84 dB).
    void init(std::int16_t* buffer, std::size_t frames, float fs);

    /// @brief Set one tap.
    /// @param tap which tap, 0 - 3.
    /// @param seconds its delay time, clamped to what the buffer holds.
    /// @param level its level, 0..1.
    void setTap(int tap, float seconds, float level, bool moving = false);

    /// @brief Set the two feedback paths.
    /// @param toDelay how much of the summed taps returns to the line's input.
    /// @param toFilter how much returns to the filter input, 0..1.
    void setFeedback(float toDelay, float toFilter);

    /// @brief Run one sample through the line.
    /// @param in the signal from after the filters, already summed to mono.
    /// @return the summed taps, to be added after the amplifiers.
    float process(float in);

    /// @brief What the last @ref process offers the filter input.
    /// @return the summed taps scaled by the second feedback control.
    float toFilterInput() const { return filterReturn; }

    /// @brief Whether the line has emptied.
    /// @return true when nothing is left to hear.
    /// @warning Skipping a delay freezes its write head while real time runs
    ///          on, which leaves the line holding audio that lines up with
    ///          nothing. Clear it on the way in or keep calling it.
    bool idle() const { return quiet >= length; }

private:
    float read(std::size_t i) const { return line ? line[i] : static_cast<float>(narrow[i]) * (1.0f / 16384.0f); }
    void store(std::size_t i, float v);

    float* line = nullptr;
    std::int16_t* narrow = nullptr;   ///< the 16-bit memory, when that is what it was given
    std::size_t length = 0;
    std::size_t write = 0;
    std::size_t quiet = 0;
    float fs = 44100.0f;
    float tapSamples[delayTapCount] = {};
    float tapLevel[delayTapCount] = {};
    float feedbackToDelay = 0.0f;
    float feedbackToFilter = 0.0f;
    float filterReturn = 0.0f;
    float returnDc = 0.0f;      ///< the DC the filter input's coupling keeps out of Feedback 2
};

}  // namespace evolver
