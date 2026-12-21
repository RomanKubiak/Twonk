#pragma once

#include "OdysseyLink.hpp"
#include "SynthPattern.hpp"

#include <array>
#include <cstdint>
#include <vector>

/// @file SynthPlayer.hpp
/// @brief Plays the synth rolls out to the board.

/// @brief Holds a @ref SynthPattern per odyssey voice and plays them from the transport.
///
/// Notes have length, so this has to remember what it has started and release it at the
/// right step - unlike the sampler's one-shot steps. It walks every step between the last
/// frame and this one rather than only looking at the current one, so a slow frame cannot
/// swallow a note.
class SynthPlayer {
public:
    static constexpr int voiceCount = OdysseyLink::voiceCount;
    static constexpr int maxSounding = 16;   ///< Notes one voice can hold at once.

    SynthPlayer();

    SynthPattern& pattern(int voice);              ///< @brief Voice @p voice's roll.
    const SynthPattern& pattern(int voice) const;  ///< @brief Voice @p voice's roll, read-only.

    /// @brief Advance playback and send what changed.
    /// @param tick    Transport tick (24 PPQN).
    /// @param running Whether the transport is playing.
    /// @param link    Where to send notes; may be disconnected.
    void update(std::int64_t tick, bool running, OdysseyLink& link);

    /// @brief Release everything we have started.
    void stopAll(OdysseyLink& link);

    /// @brief Step within voice @p voice's roll, or -1 while stopped.
    int currentStep(int voice) const;

    /// @brief Whether voice @p voice is muted.
    bool muted(int voice) const;
    void setMuted(int voice, bool mute);           ///< @brief Mute or unmute a voice.

    /// @brief It plays every note of a chord (over MIDI), not only the two the board would sound.
    void setPoly(int voice, bool on);
    bool poly(int voice) const;

    /// @brief Stop sending a voice's notes to the board, and just report them instead.
    ///
    /// Used when the step sequencer has taken the notes: the roll keeps running, but what
    /// it plays becomes a transposition rather than a note. The roll is not silenced or
    /// bypassed, so switching back picks up mid-pattern.
    void setDiverted(int voice, bool on);
    bool diverted(int voice) const;

    /// @brief The last note the roll started on a diverted voice, or -1.
    int divertedNote(int voice) const;

private:
    /// @brief A note we have pressed and must release.
    struct Sounding {
        int pitch = -1;
        std::int64_t endStep = 0;   ///< absolute step at which to release it
    };

    struct VoiceState {
        std::array<Sounding, maxSounding> sounding{};
        int step = -1;
        bool mute = false;
        bool poly = false;
        bool divert = false;    ///< notes are reported rather than played
        int lastNote = -1;      ///< the last note it would have played
    };

    void releaseDue(int voice, std::int64_t absStep, OdysseyLink& link);
    void startAt(int voice, std::int64_t absStep, OdysseyLink& link);

    std::array<SynthPattern, voiceCount> patterns;
    std::array<VoiceState, voiceCount> voices;
    std::int64_t lastTick = -1;
    bool wasRunning = false;
    std::vector<int> scratch;   ///< reused by soundingAt, so playback does not allocate
};
