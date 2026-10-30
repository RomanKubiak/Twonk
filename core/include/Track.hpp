#pragma once

#include <array>
#include <cstdint>
#include <string>

/// @brief One sequencer lane.
///
/// Every track runs its own step position from the global tick, so tracks with different lengths
/// and clock divisions drift against each other (polymeter).
class Track {
public:
    static constexpr int maxSteps = 64;  ///< Maximum steps in a track.

    /// @brief Where a track's sound comes from: the synth @ref Sampler or the SFZ @ref SfzEngine.
    enum class Source { synth, sample };

    /// @brief A selectable clock division.
    struct Division {
        const char* label;  ///< Display label, e.g. "1/16".
        int ticksPerStep;   ///< Transport ticks (24 PPQN) advanced per step.
    };

    /// @brief The selectable clock divisions, coarsest last.
    static constexpr std::array<Division, 6> divisions{{
        {"1/32", 3}, {"1/16T", 4}, {"1/16", 6}, {"1/8T", 8}, {"1/8", 12}, {"1/4", 24},
    }};
    static constexpr int defaultDivision = 2;  ///< Index of the default division ("1/16").

    /// @brief Construct a track.
    /// @param name        Display name.
    /// @param sampleTrack Teensy sample slot the steps trigger.
    /// @param output      Output number (1..8) the steps route to.
    Track(std::string name, int sampleTrack, int output);

    /// @brief Track display name.
    const std::string& name() const { return trackName; }

    bool step(int index) const;        ///< @brief Whether step @p index is active.
    void setStep(int index, bool on);  ///< @brief Set step @p index on or off.
    void toggleStep(int index);        ///< @brief Flip step @p index.

    int length() const { return stepCount; }  ///< @brief Number of active steps.
    void setLength(int length);               ///< @brief Set the step count, clamped to [1, @ref maxSteps].

    int division() const { return divisionIndex; }  ///< @brief Current division index into @ref divisions.
    void setDivision(int index);                     ///< @brief Set the division by index.
    const char* divisionLabel() const { return divisions[divisionIndex].label; }  ///< @brief Current division label.

    bool isMuted() const { return muted; }              ///< @brief Whether the track is muted.
    void setMuted(bool mute) { muted = mute; }          ///< @brief Mute or unmute the track.

    Source source() const { return trackSource; }           ///< @brief The track's sound source.
    void setSource(Source source) { trackSource = source; } ///< @brief Set the sound source.

    int sampleTrack() const { return sample; }   ///< @brief Teensy sample slot the steps trigger.
    void setSampleTrack(int track);              ///< @brief Set the sample slot.
    int output() const { return audioOutput; }   ///< @brief Output number (1..8) the steps route to.
    void setOutput(int output);                  ///< @brief Set the output number.

    /// @brief Advance this track's step position from the global tick.
    /// @param tick    Current transport tick (24 PPQN).
    /// @param running Whether the transport is playing.
    void updatePosition(int64_t tick, bool running);

    /// @brief Current step index, or -1 while the transport is stopped.
    int position() const { return currentStep; }

private:
    std::string trackName;                  ///< Display name.
    std::array<bool, maxSteps> steps{};     ///< Per-step on/off state.
    int stepCount = 16;                     ///< Active step count.
    int divisionIndex = defaultDivision;    ///< Index into @ref divisions.
    bool muted = false;                     ///< Mute state.
    Source trackSource = Source::synth;     ///< Sound source (synth drum vs SFZ sample).
    int sample = 1;                         ///< Teensy sample slot.
    int audioOutput = 1;                    ///< Output number (1..8).
    int currentStep = -1;                   ///< Current step, -1 while stopped.
};
