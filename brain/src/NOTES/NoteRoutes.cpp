#include "NoteRoutes.hpp"

#include <algorithm>

/// @file NoteRoutes.cpp
/// @brief The sequencers' targets as jacks: see NoteRoutes.hpp.

namespace noteroutes {
namespace {
/// @brief Targets that follow each other, units of one place.
struct Run {
    int first, count, place;
};
constexpr Run runs[] = {
    {Seq1601::oddy1, 3, MidiHub::oddy},       {Seq1601::evoA, 4, MidiHub::evo},         {Seq1601::tb1, 4, acid303},
    {Seq1601::chip1, 8, MidiHub::chip},       {Seq1601::drone1, 2, MidiHub::droneOut},
    {Seq1601::mc202, 1, MidiHub::mc202Out},   {Seq1601::slicer, 1, MidiHub::slicerOut},
    {Seq1601::rack1, e99::channels, MidiHub::rackOut},
};
}  // namespace

int units(int place)
{
    if (MidiHub::isFx(place) || MidiHub::synthOf(place).kind >= 0) return 1;
    if (place == samplers || place == drums) return hiveTracks;
    if (place == MidiHub::droneOut) return 3;   // the drone, the SWARM, PARTIALS
    for (const Run& r : runs)
        if (r.place == place) return r.count;
    return 0;
}

Route routeOf(int target)
{
    if (target == Seq1601::partials) return {MidiHub::droneOut, 2};
    if (target == Seq1601::proOne2) return {MidiHub::proOneOut, 0};   // one Pro-One: an old PRO-ONE 2 plays it too
    if (target >= Seq1601::vacmod1 && target <= Seq1601::vacmod4) return {MidiHub::vacmodOut, 0};
    if (target >= Seq1601::fx1 && target < Seq1601::fx1 + fxlines::count) return {MidiHub::fxOut + target - Seq1601::fx1, 0};
    if (const synths::Id s = Seq1601::synthOf(target); s.kind >= 0) return {MidiHub::synthOut(s.kind, s.index), 0};
    for (const Run& r : runs)
        if (target >= r.first && target < r.first + r.count) return {r.place, target - r.first};
    return {};
}

int targetOf(const Route& at)
{
    if (at.unit < 0 || at.unit >= units(at.place)) return Seq1601::off;
    if (at.place == MidiHub::droneOut && at.unit == 2) return Seq1601::partials;
    if (MidiHub::isFx(at.place)) return Seq1601::fx1 + at.place - MidiHub::fxOut;
    if (const synths::Id s = MidiHub::synthOf(at.place); s.kind >= 0) return Seq1601::synthTarget(s.kind, s.index);
    for (const Run& r : runs)
        if (r.place == at.place) return r.first + at.unit;
    return Seq1601::off;
}

Route hiveRouteOf(int target)
{
    if (target <= 0) return {};
    if (target <= hiveTracks) return {samplers, target - 1};
    if (target <= 2 * hiveTracks) return {drums, target - 1 - hiveTracks};
    return routeOf(target - 2 * hiveTracks);
}

int hiveTargetOf(const Route& r)
{
    if (r.place == samplers || r.place == drums) return r.unit >= 0 && r.unit < hiveTracks ? 1 + r.unit + (r.place == drums ? hiveTracks : 0) : 0;
    const int target = targetOf(r);
    return target == Seq1601::off ? 0 : target + 2 * hiveTracks;
}

std::string unitName(const Route& r)
{
    if (r.place == samplers) return "SAMPLER " + std::to_string(r.unit + 1);
    if (r.place == drums) return "DRUM " + std::to_string(r.unit + 1);
    return Seq1601::targetName(targetOf(r));
}

}  // namespace noteroutes
