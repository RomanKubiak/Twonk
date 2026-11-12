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
    static constexpr int maxSounding = 8;   ///< Notes one voice can hold at once.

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
    };

    void releaseDue(int voice, std::int64_t absStep, OdysseyLink& link);
    void startAt(int voice, std::int64_t absStep, OdysseyLink& link);

    std::array<SynthPattern, voiceCount> patterns;
    std::array<VoiceState, voiceCount> voices;
    std::int64_t lastTick = -1;
    bool wasRunning = false;
    std::vector<int> scratch;   ///< reused by soundingAt, so playback does not allocate
};
