#pragma once

#include "TransportLine.hpp"

#include <cstdint>
#include <functional>

/// @file Clock.hpp
/// @brief The transport's tempo clock.

/// @brief The transport's tempo clock at 24 PPQN, kept in audio frames.
///
/// Its time is the audio engine's sample clock (the frames rendered so far), not the wall clock:
/// a step's frame is worked out exactly from the tick, so the sequencer can place every step on
/// the very sample it falls on, whatever the UI's frame rate. Without an engine (a screenshot
/// run) it counts frames from the steady clock instead. The tick count is derived from an
/// anchor, so it never drifts; a tempo change re-anchors at the current position, and a start
/// anchors a little ahead (@ref leadSeconds) so its first step can still be placed on time.
class Clock {
public:
    static constexpr int ppqn = TransportLine::ppqn;   ///< Pulses (ticks) per quarter note.
    static constexpr double leadSeconds = 0.03;        ///< how far ahead of the audio a start lands

    /// @brief Where the frames come from (the engine's frames rendered) and how many a second.
    ///        Unset, or returning a negative number, the steady clock stands in at 48 kHz.
    void setFrameSource(std::function<std::int64_t()> frames, std::function<double()> rate);

    /// @brief Set the tempo, held to 20 .. 300 BPM, and re-anchor at the current position.
    void setTempo(double bpm);
    double tempo() const { return bpm; }   ///< BPM
    void start(double tick = 0.0);   ///< @brief Run from @p tick, that tick a lead ahead.
    void stop();    ///< @brief Stop and reset to tick 0.
    void pause();   ///< @brief Hold the current tick.
    void resume();  ///< @brief Continue from the held tick, a lead ahead.
    /// @brief Run with tick @p tick on frame @p frame at @p bpm (a line from elsewhere: the
    ///        loop server's leader). The frame may be past or to come.
    void startAt(std::int64_t frame, double tick, double bpm);
    /// @brief Keep to a line from elsewhere while running: a new tempo is taken at once, a
    ///        small difference a quarter at a time, a large one (over 50 ms) at once.
    /// @return how far ahead of it this clock was, seconds; 0 when it stands or takes a new tempo.
    double align(std::int64_t frame, double tick, double bpm);
    bool isRunning() const { return running; }   ///< started and not stopped or paused, the lead included
    /// @brief Read the frames again; call once per frame. Re-anchors if the source jumped (the
    ///        audio device was restarted).
    void update();
    /// @brief The current tick (24 PPQN), never below 0.
    int64_t tick() const { return currentTick; }

    /// @brief The line as it is: anchor, tempo, rate. What the audio thread is given.
    TransportLine::Snapshot line() const;
    /// @brief The frame now, as the source says.
    std::int64_t now() const;
    /// @brief Bumped by every change of the line, so its readers know to look again.
    std::uint32_t version() const { return changes; }

private:
    double rate() const;
    double tickAt(std::int64_t frame) const;

    std::function<std::int64_t()> frameSource;
    std::function<double()> rateSource;
    double bpm = 120.0;
    bool running = false;
    double anchorTick = 0.0;
    std::int64_t anchorFrame = 0;
    std::int64_t lastFrame = -1;    ///< the source at the last update, to see it jump
    double lastRate = 48000.0;
    int64_t currentTick = 0;
    std::uint32_t changes = 0;
};
