#pragma once

#include "MIDI/MidiHub.hpp"
#include "Seq1601.hpp"

#include <string>

/// @file NoteRoutes.hpp
/// @brief The NOTES sequencers' targets as the ROUTING page patches them: a jack, and which of the
///        voices, units or tracks behind it.
namespace noteroutes {

/// @brief The jacks: MidiHub's destinations, and past them what only the sequencers play.
enum Place : int { acid303 = MidiHub::allDestinations, samplers, drums, placeCount };

struct Route {
    int place = MidiHub::off;
    int unit = 0;   ///< From 0.
    bool operator==(const Route& o) const { return place == o.place && unit == o.unit; }
};

/// @brief How many units a sequencer can choose from at @p place; 0: it cannot play there.
int units(int place);
/// @brief A unit's name: "ODDY V2", "EVO A", "DRUM 7".
std::string unitName(const Route& r);

/// @brief A Seq1601::Target as a route, and back (Seq1601::off where there is none).
Route routeOf(int target);
int targetOf(const Route& r);

/// @brief A HIVE's target (it has the samplers and the drums too, see HiveView::targetName) as a route, and back.
constexpr int hiveTracks = 16;   ///< SAMPLER 1-16, DRUM 1-16
Route hiveRouteOf(int target);
int hiveTargetOf(const Route& r);

}  // namespace noteroutes
