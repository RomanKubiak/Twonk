#pragma once

#include "MIDI/MidiHub.hpp"
#include "SEQ1601/Seq1601.hpp"

#include <string>

/// @file NoteRoutes.hpp
/// @brief The NOTES sequencers' targets as the ROUTING page patches them: a jack, and which of the
///        voices, units or tracks behind it.
namespace noteroutes {

/// @brief The jacks: MidiHub's destinations, and past them what only the sequencers play.
enum Place : int { acid303 = MidiHub::allDestinations, samplers, drums, placeCount };

/// @brief One end of a cable: a jack and the unit behind it.
struct Route {
    int place = MidiHub::off;   ///< a MidiHub destination or a @ref Place
    int unit = 0;   ///< From 0.
    bool operator==(const Route& o) const { return place == o.place && unit == o.unit; }   ///< the same jack and unit
};

/// @brief How many units a sequencer can choose from at @p place; 0: it cannot play there.
int units(int place);
/// @brief A unit's name: "ODDY V2", "EVO A", "DRUM 7".
std::string unitName(const Route& r);

/// @brief A Seq1601::Target as a route; place MidiHub::off when it is none.
Route routeOf(int target);
/// @brief And back; Seq1601::off where there is none.
int targetOf(const Route& r);

constexpr int hiveTracks = 16;   ///< SAMPLER 1-16, DRUM 1-16
/// @brief A HIVE's target as a route (it has the samplers and the drums too, see HiveView::targetName).
Route hiveRouteOf(int target);
/// @brief And back; 0, which is OFF, where there is none.
int hiveTargetOf(const Route& r);

}  // namespace noteroutes
