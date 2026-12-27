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
///
/// The loop crosses the converters on the real instrument, once per trip, and
/// that is worth more thought than the obvious conclusion. The 24-bit
/// quantisation is not it: at -144 dB it is inaudible however many times it
/// compounds. What the converters really impose on the loop is a band limit -
/// a reconstruction filter on the way out and an anti-alias filter on the way
/// back - and a fixed latency. The band limit is modelled here. The latency is
/// not, because guessing it would be worse than leaving it out: a loop tuned
/// to 100 Hz is 10 ms long, so even twenty samples of converter delay would
/// pull it most of a semitone, and a wrong guess would be audible as a tuning
/// error blamed on something else. It wants measuring against the hardware.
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

    /// @brief Set the band limit the converters impose on the loop.
    /// @param cutoffHz corner of the one-pole in the loop; zero removes it.
    void setBandLimit(float cutoffHz);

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
    float bandCoeff = 1.0f;     ///< the converters' band limit; 1 is no limit
    float banded = 0.0f;        ///< its state
    float dcCoeff = 0.0f;       ///< the loop's DC block (AC coupling in the analog path)
    float rumble = 0.0f;        ///< the slow part of the loop's own noise
    float dcState = 0.0f;       ///< its state
    unsigned noise = 12345u;    ///< the loop's own noise floor
};

}  // namespace evolver
