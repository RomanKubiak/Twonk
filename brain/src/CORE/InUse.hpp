#pragma once

#include <functional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

class Parameter;
class Parameters;

/// @file InUse.hpp
/// @brief Which parameters belong to something the session has: the ones the pickers offer.

/// @brief Tells the parameters of what is in use from those that are merely registered.
///
/// Most of the registry is always there - every track of the pool, every loop rack, every input - whether or not
/// the session has it. A parameter sits in one or more *places*, each inside the one before: "track.3.fx1.type" in
/// "track.3" and "track.3.fx1". It is in use while all of them are. An insert slot is while it holds an effect, an EQ
/// or a compressor while it is on (its switch belongs to the strip, so that it can be switched on), a bus while something
/// is sent to it or it holds an effect; the rest is asked of the @ref Query. Made anew for each list: it remembers its answers.
class InUse {
public:
    /// @brief Whether place @p place, "track.3" or "mod.lfo.1", is in use; true for one it does not know.
    using Query = std::function<bool(const std::string& place, const InUse& self)>;

    /// @brief Look through @p params (not owned) once: what is not at its default, what is sent where. What
    ///        changes later is not seen. @p query answers for places this does not know. Control thread.
    InUse(const Parameters& params, Query query);

    bool has(const Parameter& param) const;            ///< @brief Neither retired nor of something not in use.
    bool place(const std::string& name) const;         ///< @brief Whether that place is, not counting what it sits in.
    /// @brief Whether any value of @p place (the outermost, "tb303.1") is not where it started.
    bool touched(const std::string& place) const { return moved.count(place) != 0; }
    /// @brief The places parameter @p id sits in, the outermost first.
    static std::vector<std::string> placesOf(const std::string& id);

private:
    bool ask(const std::string& name) const;

    const Parameters& params;
    Query query;
    std::unordered_set<std::string> moved;
    std::set<std::pair<std::string, std::string>> sent;   ///< bus, and the place that sends to it
    std::set<std::string> filled;                         ///< buses holding an effect
    mutable std::unordered_map<std::string, bool> known;
};
