#pragma once

#include <chrono>
#include <cstdint>

// Internal tempo clock at 24 PPQN. The tick count is derived from the time since an anchor,
// so it does not drift with the frame rate; tempo changes re-anchor at the current position.
class Clock {
public:
    static constexpr int ppqn = 24;

    void setTempo(double bpm);
    double tempo() const { return bpm; }

    void start();
    void stop();
    void pause();
    void resume();
    bool isRunning() const { return running; }

    void update();
    int64_t tick() const { return currentTick; }

private:
    using TimePoint = std::chrono::steady_clock::time_point;

    double ticksSinceAnchor(TimePoint now) const;

    double bpm = 120.0;
    bool running = false;
    double anchorTick = 0.0;
    TimePoint anchorTime;
    int64_t currentTick = 0;
};
