/// @file
/// @brief The tuned feedback loop that wraps the analog filters.
#pragma once

namespace evolver {

/// @brief A tuned delay in the loop around the filter section.
///
/// The loop runs out of the summing node through the effects, the converters
/// and both analog filters, and back in through a gain: the signal path's own
/// block diagram labels it "Dave's fave". Its length is what sets the pitch it
/// sings at, so the frequency control is a delay length and not a filter: the
/// manual's note that the exact frequency is pulled sharp or flat by the filter
/// cutoff and pole count is what a tuned loop does, because those change the
/// phase around it.
///
/// Frequency steps in semitones from F0 to C4, which is MIDI notes 17 to 60.
class Feedback {
public:
    /// @brief Prepare the loop and give it its memory.
    /// @param buffer at least @p frames samples; the longest loop is the
    ///        lowest note, so about 23 ms at F0.
    /// @param frames how long @p buffer is.
    /// @param fs sample rate in Hz.
    /// @note The buffer must outlive the loop. Nothing here allocates.
    void init(float* buffer, int frames, float fs);

    /// @brief Set the loop's pitch and depth.
    /// @param semitone 0 - 43, which is F0 to C4 as the hardware counts it.
    /// @param amount 0..1; towards the top the loop sings on its own.
    /// @param grunge whether to let the loop get nasty at high levels.
    void set(float semitone, float amount, bool grunge);

    /// @brief Take one sample from the end of the loop and give back what goes
    ///        into the summing node.
    /// @param fromFilter this sample's signal from after the highpass.
    /// @return what to add at the summing node.
    float process(float fromFilter);

private:
    float* line = nullptr;
    int length = 0;
    int write = 0;
    float fs = 44100.0f;
    float delaySamples = 0.0f;
    float gain = 0.0f;
    bool nasty = false;         ///< grunge
};

}  // namespace evolver
