#include "Clock.hpp"

#include <algorithm>
#include <cmath>

void Clock::setTempo(double newBpm)
{
    newBpm = std::clamp(newBpm, 20.0, 300.0);
    if (running) {
        const TimePoint now = std::chrono::steady_clock::now();
        anchorTick += ticksSinceAnchor(now);
        anchorTime = now;
    }
    bpm = newBpm;
}

void Clock::start()
{
    anchorTick = 0.0;
    currentTick = 0;
    anchorTime = std::chrono::steady_clock::now();
    running = true;
}

void Clock::stop()
{
    running = false;
    anchorTick = 0.0;
    currentTick = 0;
}

void Clock::pause()
{
    if (!running)
        return;
    anchorTick += ticksSinceAnchor(std::chrono::steady_clock::now());
    running = false;
}

void Clock::resume()
{
    if (running)
        return;
    anchorTime = std::chrono::steady_clock::now();
    running = true;
}

void Clock::update()
{
    if (running)
        currentTick = static_cast<int64_t>(std::floor(anchorTick + ticksSinceAnchor(std::chrono::steady_clock::now())));
}

double Clock::ticksSinceAnchor(TimePoint now) const
{
    const double seconds = std::chrono::duration<double>(now - anchorTime).count();
    return seconds * bpm / 60.0 * ppqn;
}
