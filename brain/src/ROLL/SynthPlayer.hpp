#pragma once

#include "CTRLR/OdysseyLink.hpp"
#include "SynthPattern.hpp"
#include "TRANSPORT/TransportLine.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

/// @file SynthPlayer.hpp
/// @brief Plays the synth rolls on the audio clock.

/// @brief Holds a @ref SynthPattern per odyssey voice and plays them from the transport.
///
/// The App pumps it every frame, as it does the other sequencers' (PolySeq): what falls due in the next stretch of the
/// audio clock goes out with the frame it is for. Notes have length, so it remembers what it has started and lets it go at
/// its end, which is looked up in the roll as it is then: a note made longer while it sounds sounds longer, one deleted
/// stops. UI thread only.
class SynthPlayer {
public:
    static constexpr int voiceCount = OdysseyLink::voiceCount;   ///< the odyssey board's, a roll each
    static constexpr int maxSounding = 32;   ///< Notes one voice can hold at once.

    /// @brief Where the notes go. @p frame 0: now.
    struct Out {
        virtual ~Out() = default;
        virtual void on(int voice, int note, int velocity, std::uint64_t frame) = 0;   ///< @p voice from 0, @p note as MIDI has it
        virtual void off(int voice, int note, std::uint64_t frame) = 0;   ///< the same note let go of
        /// @brief A note with events or a sound begins; @p key names it until @ref end. Before its @ref on.
        virtual void begin(int voice, const SynthPattern::Note& note, std::uint64_t key, std::uint64_t frame) { (void)voice, (void)note, (void)key, (void)frame; }
        /// @brief What @ref begin named so ends; after its @ref off.
        virtual void end(int voice, std::uint64_t key, std::uint64_t frame) { (void)voice, (void)key, (void)frame; }
    };

    SynthPattern& pattern(int voice);              ///< @brief Voice @p voice's roll.
    const SynthPattern& pattern(int voice) const;  ///< @brief Voice @p voice's roll, read-only.

    /// @brief Send everything due from the last call's end up to @p horizon (audio frames; @p now: the one being made).
    void pump(Out& out, std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& line);
    /// @brief Let go of everything started.
    void silence(Out& out);

    int currentStep(int voice) const;              ///< @brief Step within voice @p voice's roll, or -1 while stopped.
    double heard(int voice) const;                 ///< @brief The same with how far into the step.
    bool sounding(int voice, std::uint32_t id) const;   ///< @brief Whether that note is.

    bool muted(int voice) const;                   ///< @brief Whether voice @p voice is muted.
    void setMuted(int voice, bool mute);           ///< @brief Mute or unmute a voice.

    /// @brief It plays every note of a chord (over MIDI), not only the two the board would sound.
    void setPoly(int voice, bool on);
    bool poly(int voice) const;   ///< as @ref setPoly left it
    /// @brief Whether a note of @p voice at tick @p tick is to be heard (a clip of the TON4BLE page may hold the roll back); none set: all are.
    std::function<bool(int voice, double tick)> lets;

private:
    /// @brief A note we have pressed and must release.
    struct Sounding {
        std::uint32_t id = 0;
        std::uint64_t key = 0;     ///< for Out::begin / end; 0: it had none
        int pitch = -1;            ///< the note that went out, -1: only its sound plays
        int velocity = 0;
        double from = 0.0;         ///< the tick it started on
        std::int64_t frame = 0;    ///< ... and the frame
        int glided = 0;            ///< steps of its line played
    };
    struct VoiceState {
        std::vector<Sounding> on;
        double position = -1.0;
        bool mute = false;
        bool poly = false;
    };
    struct Hit { double tick; int index; };

    void advance(int voice, double tick, Out& out, std::int64_t now, const TransportLine::Snapshot& line);
    void letGo(int voice, const Sounding& s, std::int64_t frame, std::int64_t now, Out& out);

    std::array<SynthPattern, voiceCount> patterns;
    std::array<VoiceState, voiceCount> voices;
    std::vector<Hit> hits;         ///< one window's, reused
    bool going = false;
    double doneTo = 0.0;           ///< the tick up to which everything went out
    std::int64_t lastNow = 0;
    std::uint64_t keys = 0;
};
