#pragma once

#include "ParamLock.hpp"
#include "Track.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class CellRack;
class Engine;
class Parameter;
class Parameters;
class SamplePacks;

/// @file ParamLocks.hpp
/// @brief Parameter locks as they are listed, shown and played; the lanes themselves are in ParamLock.hpp.

/// @brief What the lanes of parameter locks need besides themselves (ParamLock.hpp): the parameters a track's sound
///        has, their names and values as text, and the way to its engine.
///
/// A drum machine's go to its cell and a sampler track's to the sampler on their own sample; a drum synth's hold for
/// whole audio blocks. VELOCITY and a sampler track's SOUND belong to a hit: they are looked up when it is played
/// (@ref at). Control thread.
class ParamLocks {
public:
    /// @brief None of them is owned; all outlive it.
    ParamLocks(Parameters& params, const SamplePacks& packs, CellRack& rack, Engine& engine) : params(params), packs(packs), rack(rack), engine(engine) {}

    /// @brief What track @p track can have locked, its own sound's first.
    std::vector<plock::Choice> choices(int track) const;
    /// @brief What a lane that locks @p id is called on @p track; "?" when the track has no such parameter now.
    std::string name(int track, const std::string& id) const;
    /// @brief @p value (0 to 1) of parameter @p id as text.
    std::string text(int track, const std::string& id, float value) const;
    /// @brief Where parameter @p id stands, 0 to 1.
    float standing(const std::string& id) const;

    /// @brief Send the locks of step @p step of @p track, which lasts from stream frame @p from to @p to.
    void play(const Track& track, int index, int step, std::uint64_t from, std::uint64_t to) const;
    /// @brief The value the lanes of @p track hold parameter @p param at on @p phase (0 to 1) of step @p step; none: as set.
    static std::optional<float> at(const Track& track, int step, const Parameter& param, double phase);
    /// @brief @p value (0 to 1) in the range of @p param, a whole number where it takes those.
    static float inRange(const Parameter& param, float value);

private:
    Parameters& params;
    const SamplePacks& packs;
    CellRack& rack;
    Engine& engine;
};
