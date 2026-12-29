#pragma once

#include <array>
#include <cmath>
#include <string>

/// @file ParamLock.hpp
/// @brief Parameter locks: a lane of steps under a track that holds one of its sound's parameters at a value
///        for as long as a step lasts. Any number of lanes to a track; they run with its steps.

namespace plock {

constexpr int steps = 64;   ///< As many as Track::maxSteps.

/// @brief One step of a lane.
struct Step {
    bool on = false;   ///< Whether it locks.
    float value = -1.0f;   ///< In the parameter's range as 0 to 1; below 0: never set, it starts at the lane's last.
    int ratchet = 1;       ///< STUTTER: the step in this many parts, the value held in the first half of each.
};

/// @brief One lane: the parameter it locks, and its steps. Control thread.
struct Lane {
    std::string param;     ///< The id of what it locks.
    float last = 0.5f;     ///< The value set last: what a new step starts with.
    std::array<Step, steps> step{};   ///< Step n runs with the track's step n.

    /// @brief Step @p s (0 to @ref steps - 1, not checked) on or off; one never set starts at the lane's @c last.
    void turn(int s, bool on)
    {
        Step& x = step[static_cast<std::size_t>(s)];
        x.on = on;
        if (on && x.value < 0.0f) x.value = last;
    }
    /// @brief The value of step @p s, brought within 0 to 1; new steps start with it from then on.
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
    /// The parameter's id, its name in the list ...
    std::string id, label, group;   ///< ... and the heading it is listed under.
    bool own = false;   ///< Of the track's own sound: shown first.
};

}  // namespace plock
