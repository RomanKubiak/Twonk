#include "ClockFollower.hpp"

#include <algorithm>
#include <cmath>

/// @file ClockFollower.cpp
/// @brief The line through a MIDI clock's ticks.

namespace {
constexpr std::size_t window = 96;     ///< ticks the line goes through: four beats
constexpr std::size_t enough = 4;      ///< ticks before there is a tempo
}

void ClockFollower::reset()
{
    ticks.clear();
    number = 0.0;
    slope = base = bpm = 0.0;
    off = 0;
    running = starting = false;
    nextPosition = 0.0;
}

void ClockFollower::message(const unsigned char* bytes, std::size_t count, Time at)
{
    if (count == 0) return;
    switch (bytes[0]) {
    case 0xF8: tick(at); break;
    case 0xFA:   // the first beat is the next tick
        starting = true;
        running = false;
        nextPosition = 0.0;
        break;
    case 0xFB:   // from the song position, or from where it stopped
        starting = true;
        running = false;
        break;
    case 0xFC:
        if (running || starting) ++stops;
        running = starting = false;
        break;
    case 0xF2:   // in 16ths: six ticks each
        if (count >= 3 && !running) nextPosition = 6.0 * (bytes[1] + 128.0 * bytes[2]);
        break;
    default: break;
    }
}

void ClockFollower::tick(Time at)
{
    if (ticks.empty()) origin = at;
    double t = std::chrono::duration<double>(at - origin).count();
    if (!ticks.empty() && t - lastSeconds > silence) {   // it was away: a new clock, and not where it was
        const bool begins = starting;
        const double position = nextPosition;
        reset();
        starting = begins;
        nextPosition = position;
        origin = at;
        t = 0.0;
    }
    lastSeconds = t;
    ++total;
    number += 1.0;
    if (starting) {
        starting = false;
        running = true;
        from = nextPosition;
        ++starts;
    }
    if (running) nextPosition += 1.0;   // from here on the one after this
    if (slope > 0.0 && ticks.size() >= enough) {
        // off the line, the same way again and again: the tempo was turned
        const double error = t - (base + slope * number);
        const double much = std::max(0.0015, 0.05 * slope);
        off = error > much ? std::max(off, 0) + 1 : error < -much ? std::min(off, 0) - 1 : 0;
        if (std::abs(off) >= 4 && std::fabs(error) > 2.0 * much) {
            while (ticks.size() > enough - 1) ticks.pop_front();
            off = 0;
        }
    }
    ticks.push_back({number, t});
    while (ticks.size() > window) ticks.pop_front();
    fit();
}

void ClockFollower::fit()
{
    if (ticks.size() < enough) return;
    double mn = 0.0, mt = 0.0;
    for (const Tick& k : ticks) mn += k.n, mt += k.t;
    const double size = static_cast<double>(ticks.size());
    mn /= size;
    mt /= size;
    double nn = 0.0, nt = 0.0;
    for (const Tick& k : ticks) nn += (k.n - mn) * (k.n - mn), nt += (k.n - mn) * (k.t - mt);
    if (nt <= 0.0) return;
    slope = nt / nn;
    base = mt - slope * mn;
    // Given out in tenths, and only when it is another one for sure: the transport takes every new
    // tempo as a change. What is left over it makes up for by keeping to the line.
    const double measured = 60.0 / (24.0 * slope);
    const double sure = ticks.size() >= 72 ? 0.07 : ticks.size() >= 24 ? 0.3 : ticks.size() >= 12 ? 1.0 : 3.0;
    if (bpm == 0.0 || std::fabs(measured - bpm) > sure * std::max(1.0, bpm / 120.0)) bpm = std::round(measured * 10.0) / 10.0;
}

ClockFollower::Line ClockFollower::line(Time now) const
{
    Line l;
    l.starts = starts;
    l.stops = stops;
    l.from = from;
    l.count = total;
    if (ticks.empty()) return l;
    l.ticking = std::chrono::duration<double>(now - origin).count() - lastSeconds < silence;
    l.running = running && l.ticking;
    l.bpm = bpm;
    l.tick = running ? nextPosition - 1.0 : number;
    const double due = ticks.size() >= enough ? base + slope * number : ticks.back().t;
    l.at = origin + std::chrono::duration_cast<Time::duration>(std::chrono::duration<double>(due));
    return l;
}
