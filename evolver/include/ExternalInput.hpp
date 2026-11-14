/// @file
/// @brief The stereo audio input, and the two modulators it provides.
#pragma once

#include <cstdint>

namespace evolver {

/// @brief How the two input jacks reach the two channels.
enum class InputMode : std::uint8_t {
    stereo = 0,     ///< left to left, right to right
    leftToBoth,     ///< the left jack feeds both channels
    rightToBoth,    ///< the right jack feeds both channels
};

/// @brief The external input: level, routing, trashing, and what it measures.
///
/// An Evolver with nothing plugged in is a synthesiser and an Evolver with
/// something plugged in is an effects unit, which is the third bank of factory
/// programs. The two measurements it takes of the incoming signal - a peak
/// detector and an envelope follower - are modulation sources in their own
/// right, so the input can play the synth.
class ExternalInput {
public:
    /// @brief Prepare the input for a sample rate.
    /// @param fs sample rate in Hz.
    void init(float fs);

    /// @brief Set the controls.
    /// @param volume 0..1.
    /// @param mode how the jacks reach the channels.
    /// @param hackSteps the input hack, 0 - 14.
    void set(float volume, InputMode mode, int hackSteps);

    /// @brief Take one stereo frame in.
    /// @param leftIn the left jack.
    /// @param rightIn the right jack.
    /// @param[out] left what the left channel should mix in.
    /// @param[out] right what the right channel should mix in.
    void process(float leftIn, float rightIn, float* left, float* right);

    /// @brief The peak detector, as a modulation source.
    /// @return 0..1, falling slowly after a peak.
    float peak() const { return peakLevel; }

    /// @brief The envelope follower, as a modulation source.
    /// @return 0..1, smoothed.
    float follower() const { return followerLevel; }

private:
    float fs = 44100.0f;
    float gain = 0.0f;
    InputMode routing = InputMode::stereo;
    int hack = 0;
    float peakLevel = 0.0f;
    float followerLevel = 0.0f;
    float peakFall = 0.0f;      ///< per-sample decay of the peak detector
    float followerRise = 0.0f;  ///< one-pole coefficient for the follower
};

}  // namespace evolver
