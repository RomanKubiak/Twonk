#pragma once

#include <array>
#include <cmath>
#include <string>

/// @file ParamLock.hpp
/// @brief Parameter locks: a lane of steps under a track that holds one of its sound's parameters at a value
///        for as long as a step lasts. Any number of lanes to a track; they run with its steps.

namespace plock {

constexpr int steps = 64;   ///< As many as Track::maxSteps.

struct Step {
    bool on = false;
    float value = -1.0f;   ///< In the parameter's range as 0 to 1; below 0: never set, it starts at the lane's last.
    int ratchet = 1;       ///< STUTTER: the step in this many parts, the value held in the first half of each.
};

struct Lane {
    std::string param;     ///< The id of what it locks.
    float last = 0.5f;     ///< The value set last: what a new step starts with.
    std::array<Step, steps> step{};

    void turn(int s, bool on)
    {
        Step& x = step[static_cast<std::size_t>(s)];
        x.on = on;
        if (on && x.value < 0.0f) x.value = last;
    }
    void setValue(int s, float v)
    {
        last = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
        step[static_cast<std::size_t>(s)].value = last;
    }
};

/// @brief Whether a step of @p ratchet parts holds its value at @p phase (0 to 1) of its length.
inline bool holdsAt(int ratchet, double phase)
{
    if (ratchet <= 1) return true;
    const double part = phase * ratchet + 1e-6;
    return part - std::floor(part) < 0.5;
}

/// @brief One of the parameters a track's lanes can lock, for the list to pick from.
struct Choice {
    std::string id, label, group;
    bool own = false;   ///< Of the track's own sound: shown first.
};

}  // namespace plock
