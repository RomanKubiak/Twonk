#pragma once

#include <chrono>
#include <cstdint>

/// @brief Internal tempo clock at 24 PPQN.
///
/// The tick count is derived from the time since an anchor, so it does not drift with the frame
/// rate; a tempo change re-anchors at the current position.
class Clock {
public:
    static constexpr int ppqn = 24;  ///< Pulses (ticks) per quarter note.

    /// @brief Set the tempo and re-anchor at the current position.
    /// @param bpm Beats per minute.
    void setTempo(double bpm);

    /// @brief Current tempo in BPM.
    double tempo() const { return bpm; }

    void start();   ///< @brief Reset to tick 0 and run.
    void stop();    ///< @brief Stop and reset to tick 0.
    void pause();   ///< @brief Hold the current tick.
    void resume();  ///< @brief Continue from the held tick.

    /// @brief Whether the clock is advancing.
    bool isRunning() const { return running; }

    /// @brief Recompute @ref tick() from the wall clock; call once per frame.
    void update();

    /// @brief Current tick count since start (24 PPQN).
    int64_t tick() const { return currentTick; }

private:
    using TimePoint = std::chrono::steady_clock::time_point;

    /// @brief Fractional ticks elapsed from the anchor to @p now at the current tempo.
    double ticksSinceAnchor(TimePoint now) const;

    double bpm = 120.0;       ///< Tempo in BPM.
    bool running = false;     ///< Whether the clock advances.
    double anchorTick = 0.0;  ///< Tick value at the anchor time.
    TimePoint anchorTime;     ///< Wall-clock time the anchor was set.
    int64_t currentTick = 0;  ///< Latest integer tick from update().
};
