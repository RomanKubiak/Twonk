#pragma once

#include "Groove.hpp"
#include "ParamLock.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

/// @file DRUMS/Track.hpp
/// @brief A track of the DRUMS sequencer: its steps, its division and where it stands.

/// @brief One sequencer lane.
///
/// Every track runs its own step position from the global tick, so tracks with different lengths
/// and clock divisions drift against each other (polymeter).
class Track {
public:
    static constexpr int maxSteps = 64;  ///< Maximum steps in a track.
    static constexpr int maxRatchet = 16;  ///< Most sub-hits a step can be divided into.
    static constexpr int inputModCount = 5;  ///< Choices of Step::inputMod.
    /// @brief Names of the Step::inputMod choices.
    static constexpr const char* modNames[inputModCount] = {"OFF", "RING L", "RING R", "AM L", "AM R"};

    /// @brief One step: on/off plus its own settings, applied on top of the track's.
    ///
    /// The tone offsets are relative to the track controls so a step follows the track when those
    /// move; all defaults mean "play exactly as the track".
    struct Step {
        bool on = false;     ///< The step triggers.
        float level = 1.0f;  ///< Hit level in [0, 1], multiplied into the track's level.
        int pitch = 0;       ///< Pitch offset in semitones, [-12, 12].
        float cutoff = 0.0f; ///< Filter cutoff offset in [-1, 1] of the track cutoff's range.
        float reso = 0.0f;   ///< Resonance offset in [-1, 1] of the track resonance's range.
        float decay = 0.0f;  ///< Decay offset in [-1, 1] of the track decay's range.
        int ratchet = 1;     ///< Sub-hits the step is divided into ("stutter"), [1, @ref maxRatchet].
        /// Modulation of the track's sound by the audio input while the step plays (as on the early
        /// Electribes): 0 off, then ring L, ring R, AM L, AM R; see @ref modNames.
        int inputMod = 0;
        float inputModDepth = 1.0f;  ///< How much of the modulated sound replaces the plain one, [0, 1].
        /// Where in time the step sits: a fraction of a step early (< 0) or late (> 0), [-0.5, 0.5]
        /// (moved with two fingers on it on the DRUMS page).
        float nudge = 0.0f;

        /// @brief Whether any setting other than on/off differs from the track's.
        bool tweaked() const;
        /// @brief Reset every setting except on/off to the track's.
        void resetSettings();
    };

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
    /// @brief Step @p index with its settings (clamped into [0, @ref maxSteps)).
    const Step& stepAt(int index) const;
    /// @brief Mutable step @p index (clamped into [0, @ref maxSteps)); call @ref clampStep after editing.
    Step& stepAt(int index);
    /// @brief Clamp every setting of step @p index into its valid range (after editing it).
    void clampStep(int index);

    int length() const { return stepCount; }  ///< @brief Number of active steps.
    void setLength(int length);               ///< @brief Set the step count, clamped to [1, @ref maxSteps].

    int division() const { return divisionIndex; }  ///< @brief Current division index into @ref divisions.
    /// @brief SWING, 50 (straight) - 75 %: every second step late by (swing - 50) / 50 of a step
    ///        (66 % a triplet feel).
    int swing() const { return swingPercent; }
    void setSwing(int percent) { swingPercent = percent < 50 ? 50 : (percent > 75 ? 75 : percent); }   ///< @brief Set it, clamped to 50 - 75.
    void setDivision(int index);                     ///< @brief Set the division by index.
    const char* divisionLabel() const { return divisions[divisionIndex].label; }  ///< @brief Current division label.

    bool isMuted() const { return muted; }              ///< @brief Whether the track is muted.
    void setMuted(bool mute) { muted = mute; }          ///< @brief Mute or unmute the track.

    int sampleTrack() const { return sample; }   ///< @brief Teensy sample slot the steps trigger.
    void setSampleTrack(int track);              ///< @brief Set the sample slot.
    int output() const { return audioOutput; }   ///< @brief Output number (1..8) the steps route to.
    void setOutput(int output);                  ///< @brief Set the output number.

    /// @brief The track's parameter locks: lanes that run with its steps (ParamLock.hpp).
    std::vector<plock::Lane>& locks() { return lockLanes; }
    const std::vector<plock::Lane>& locks() const { return lockLanes; }   ///< @brief The same, read-only.

    /// @brief The track's GROOVE: what is done to its steps as they are played.
    groove::Settings& groove() { return grooveSettings; }
    const groove::Settings& groove() const { return grooveSettings; }   ///< @brief The same, read-only.
    /// @brief Step @p index as it plays at transport tick @p tick (its place on the grid): its own
    ///        settings with the groove on them.
    Step playing(int index, std::int64_t tick) const;
    /// @brief Step @p index as it plays in the pass of the pattern that runs now (stopped: the first).
    Step playingNow(int index) const;
    /// @brief What the groove's MAKE-UP raises the track by: the level its accents took from the
    ///        steps that are on, as a factor from 1 to 2.
    float grooveGain() const;

    /// @brief Advance this track's step position from the global tick.
    /// @param tick    Current transport tick (24 PPQN).
    /// @param running Whether the transport is playing.
    void updatePosition(int64_t tick, bool running);

    /// @brief Current step index, or -1 while the transport is stopped.
    int position() const { return currentStep; }

private:
    std::string trackName;                  ///< Display name.
    std::array<Step, maxSteps> steps{};     ///< Per-step state and settings.
    int stepCount = 16;                     ///< Active step count.
    int divisionIndex = defaultDivision;    ///< Index into @ref divisions.
    int swingPercent = 50;                  ///< see @ref swing
    bool muted = false;                     ///< Mute state.
    int sample = 1;                         ///< Teensy sample slot.
    int audioOutput = 1;                    ///< Output number (1..8).
    int currentStep = -1;                   ///< Current step, -1 while stopped.
    std::int64_t passTick = 0;              ///< Where the running pass of the pattern began.
    groove::Settings grooveSettings;        ///< see @ref groove
    std::vector<plock::Lane> lockLanes;     ///< see @ref locks
    static_assert(plock::steps == maxSteps);
};
