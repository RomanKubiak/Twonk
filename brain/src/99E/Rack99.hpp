#pragma once

#include <array>

/// @file Rack99.hpp
/// @brief The 99€ page's modular rack as the core sees it: one cell (src/99E/MODULAR) with four stereo outputs that are
///        mixer strips, four inputs that any strip can be sent to, notes in on four channels and notes out.
///
/// Its modules, knobs and cables are the cell's values ("e99.md.<module>.<value>"), so the session keeps a patch as
/// it keeps any cell's. The cell runs while "e99.here" is on, so an empty project has none.
namespace e99 {

constexpr int outs = 4;    ///< Stereo outputs, a mixer strip each: "e99.out1".
constexpr int ins = 4;     ///< Mono inputs: "e99.in.a.sc.track" says which strip each hears.
constexpr int channels = 4;   ///< The sequencers' targets, "99€ 1" to "99€ 4": its MIDI channels 1 to 4.
constexpr const char* prefix = "e99";   ///< what its parameters' ids begin with
constexpr const char* key = "md";   ///< what stands before a module's number in them
constexpr const char* program = "modular";   ///< the cell's program
constexpr const char* name = "99€";   ///< the page's, and the rack's wherever it is listed
constexpr char inLetter(int in) { return static_cast<char>('a' + in); }   ///< input @p in, from 0, as its parameters have it

/// @brief What there is now, as the app last looked (App::followRack). The control thread, only.
struct Now {
    bool here = false;                    ///< The rack is on.
    bool in = false;                      ///< It has its AUDIO I/O.
    bool midiOut = false;                 ///< It has a CV to MIDI converter.
    std::array<bool, outs> out{};         ///< Something is patched into that output.
    bool operator==(const Now& o) const { return here == o.here && in == o.in && midiOut == o.midiOut && out == o.out; }   ///< nothing changed
};
/// @brief The one there is, to read and, for the App, to write.
inline Now& now()
{
    static Now state;
    return state;
}

}  // namespace e99
