#pragma once

#include <array>
#include <string>

class Parameters;

/// @file Synths.hpp
/// @brief The synths that are cells and come and go: the ACID page's Pro-Ones, Wasps, PIFs,
///        Laikas and Acid Lamas, and the POLY page's.
///
/// Up to @ref synths::each of every kind (of the POLY page's: whichever synth each is). An instance is a
/// prefix ("wasp.2"), a mixer track (ChannelMixer::synthTrack), a MIDI destination
/// (MidiHub::synthOut) and a target of the sequencers (Seq1601::synthTarget). None is there in an
/// empty project; + ADD on its page brings one, REMOVE takes it away with all it was set to. It is
/// there while "<owner>.here" is on, or for the POLY page's while "<owner>.synth" is one.
namespace synths {

enum Kind : int { proOne, wasp, pif, laika, lama, poly, kinds };   // the ACID page's before poly
constexpr int each = 4;   ///< Instances of a kind at most: their mixer tracks are fixed.

/// @brief The instances past the first of each kind came later, and are numbered on their own.
///        The Acid Lama came after everything else: all of its are numbered on their own, behind the rest
///        (ChannelMixer::lamaTracks, Seq1601::lama1, MidiHub::lamaOut), so that no session's numbers moved.
constexpr int moreKinds = kinds - 1;
constexpr int more = moreKinds * (each - 1);
constexpr int moreTracks = more - 1;   ///< The second Pro-One's track was there before them.

struct Id {
    int kind = -1;   ///< -1: none.
    int index = 0;
};
constexpr int moreOf(int kind, int index) { return (kind == poly ? moreKinds - 1 : kind) * (each - 1) + index - 1; }   ///< Not the Lama's.
constexpr Id moreAt(int k) { return {k / (each - 1) == moreKinds - 1 ? static_cast<int>(poly) : k / (each - 1), k % (each - 1) + 1}; }

inline const char* prefix(int kind)
{
    static constexpr const char* names[kinds] = {"proone", "wasp", "pif", "laika", "lama", "poly"};
    return names[kind];
}
inline std::string owner(int kind, int index) { return std::string(prefix(kind)) + "." + std::to_string(index + 1); }   ///< "wasp.2"

/// @brief What there is now, as the app last looked (@ref refresh). The control thread, only.
struct Now {
    std::array<std::array<bool, each>, kinds> here{};
    std::array<std::string, each> polyName;   ///< "JD-990"
};
inline Now& now()
{
    static Now state;
    return state;
}
inline bool here(int kind, int index) { return now().here[static_cast<std::size_t>(kind)][static_cast<std::size_t>(index)]; }

/// @brief "WASP", "WASP 2"; of the POLY page's the synth it is, "JD-990", or "POLY" for none.
inline const char* name(int kind, int index)
{
    static std::array<std::array<std::string, each>, kinds> shown;
    static constexpr const char* names[kinds] = {"PRO-ONE", "WASP", "PIF", "LAIKA", "ACID LAMA", "POLY"};
    const std::size_t i = static_cast<std::size_t>(index);
    std::string n = kind == poly && !now().polyName[i].empty() ? now().polyName[i] : names[kind];
    if (index > 0) n += " " + std::to_string(index + 1);
    std::string& s = shown[static_cast<std::size_t>(kind)][i];
    if (s != n) s = n;
    return s.c_str();
}

/// @brief Look at the parameters: which are there. One that is on is there (a session from before
///        @c here says only that). @return whether anything changed.
bool refresh(Parameters& params);
/// @brief A new one of @p kind, on; of the POLY page's the synth @p synth (CellRack::polyNames).
/// @return its index, or -1: there are @ref each.
int add(Parameters& params, int kind, int synth = 1);
/// @brief Take it away: every value of its own back to where it started, its strip's effects too.
void remove(Parameters& params, int kind, int index);

}  // namespace synths
