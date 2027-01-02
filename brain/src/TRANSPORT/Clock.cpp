#include "Clock.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

/// @file Clock.cpp
/// @brief The tempo clock: its line anchored, moved and followed.

void Clock::setFrameSource(std::function<std::int64_t()> frames, std::function<double()> rateNow)
{
    frameSource = std::move(frames);
    rateSource = std::move(rateNow);
}

double Clock::rate() const
{
    const double r = rateSource ? rateSource() : 0.0;
    return r > 0.0 ? r : 48000.0;
}

std::int64_t Clock::now() const
{
    const std::int64_t f = frameSource ? frameSource() : -1;
    if (f >= 0)
        return f;
    // no engine: the steady clock, counted in frames at the rate
    static const auto origin = std::chrono::steady_clock::now();
    return static_cast<std::int64_t>(std::chrono::duration<double>(std::chrono::steady_clock::now() - origin).count() * rate());
}

double Clock::tickAt(std::int64_t frame) const
{
    return anchorTick + static_cast<double>(frame - anchorFrame) * bpm / 60.0 * ppqn / lastRate;
}

void Clock::setTempo(double newBpm)
{
    newBpm = std::clamp(newBpm, 20.0, 300.0);
    if (newBpm == bpm)
        return;
    if (running) {   // carry on from the tick it is at (or, before a start lands, from its anchor)
        const std::int64_t f = now();
        if (f > anchorFrame) {
            anchorTick = tickAt(f);
            anchorFrame = f;
        }
    }
    bpm = newBpm;
    ++changes;
}

void Clock::start(double tick)
{
    lastRate = rate();
    anchorTick = tick;
    anchorFrame = now() + static_cast<std::int64_t>(leadSeconds * lastRate);
    currentTick = static_cast<int64_t>(tick);
    running = true;
    ++changes;
}

void Clock::stop()
{
    running = false;
    anchorTick = 0.0;
    currentTick = 0;
    ++changes;
}

void Clock::pause()
{
    if (!running)
        return;
    const std::int64_t f = now();
    if (f > anchorFrame)
        anchorTick = tickAt(f);
    running = false;
    ++changes;
}

void Clock::resume()
{
    if (running)
        return;
    lastRate = rate();
    anchorFrame = now() + static_cast<std::int64_t>(leadSeconds * lastRate);
    running = true;
    ++changes;
}

void Clock::update()
{
    const std::int64_t f = now();
    const double r = rate();
    if (lastFrame < 0 && !running)
        lastRate = r;
    // the source jumped (the audio device restarted, or the engine came and went): the line is
    // drawn again from here, at the tick it had reached
    if (lastFrame >= 0 && (f < lastFrame || f - lastFrame > static_cast<std::int64_t>(2.0 * r) || r != lastRate)) {
        if (running) {
            anchorTick = std::max(anchorTick, tickAt(lastFrame));
            anchorFrame = f;
        }
        lastRate = r;
        ++changes;
    }
    lastFrame = f;
    if (running)
        currentTick = std::max<int64_t>(0, static_cast<int64_t>(std::floor(tickAt(f))));
}

TransportLine::Snapshot Clock::line() const
{
    TransportLine::Snapshot s;
    s.running = running;
    s.anchorFrame = anchorFrame;
    s.anchorTick = anchorTick;
    s.bpm = bpm;
    s.rate = lastRate;
    return s;
}

void Clock::startAt(std::int64_t frame, double tick, double newBpm)
{
    lastRate = rate();
    bpm = std::clamp(newBpm, 20.0, 300.0);
    anchorFrame = frame;
    anchorTick = tick;
    running = true;
    currentTick = std::max<int64_t>(0, static_cast<int64_t>(std::floor(tickAt(now()))));
    ++changes;
}

double Clock::align(std::int64_t frame, double tick, double newBpm)
{
    if (!running) return 0.0;
    newBpm = std::clamp(newBpm, 20.0, 300.0);
    const double perFrame = newBpm / 60.0 * ppqn / lastRate;
    if (newBpm != bpm) {   // a new tempo: the leader's line as it is
        bpm = newBpm;
        anchorFrame = frame;
        anchorTick = tick;
        ++changes;
        return 0.0;
    }
    // where the leader's tick falls on our line, against where it says it falls
    const double ours = static_cast<double>(anchorFrame) + (tick - anchorTick) / perFrame;
    const double error = static_cast<double>(frame) - ours;   // > 0: we are ahead of it
    if (std::fabs(error) > 0.05 * lastRate) {   // far out (a stall, a jump): its line, at once
        anchorFrame = frame;
        anchorTick = tick;
        ++changes;
    } else if (std::fabs(error) > 0.0005 * lastRate) {   // a little: a quarter of the way, from here
        const std::int64_t f = std::max(now(), anchorFrame);
        anchorTick = tickAt(f) - 0.25 * error * perFrame;
        anchorFrame = f;
        ++changes;
    }
    return error / lastRate;
}
