#pragma once

#include <functional>
#include <string>
#include <vector>

class Parameter;

/// @file ParamPath.hpp
/// @brief Where a parameter is, as a player looks for it: its page, what it belongs to there, and its name.

namespace parampath {

/// @brief The levels from the page down, the parameter's own name last.
using Path = std::vector<std::string>;

/// @brief The names a session gives; what is left out keeps the one its id implies.
struct Names {
    std::function<std::string(int track)> strip;                    ///< A mixer strip's: "TRK 3 BD".
    std::function<std::string(int track)> track;                    ///< A sequencer track's: "TRK 3 BD"; a machine's sound: "BASS 1".
    std::function<std::string(const std::string& place)> place;     ///< "chip.1": "CHIP 1 SID", "track.3.fx1": "GLITCH", "video.param.0": "ZOOM"; "" for none.
    std::function<std::string(const Parameter&)> label;             ///< Its own name, where the registered one says nothing; "" for that one.
};

/// @brief The path of @p param: {"MIXER", "TRK 3 BD", "FX1 GLITCH", "MIX"}, {"ACID", "WASP", "CUTOFF"}.
///
/// The first is a page; what a strip has - its fader, sends, EQ, inserts - is under MIXER whatever feeds it.
Path of(const Parameter& param, const Names& names);

/// @brief "MIXER > TRK 3 BD > FX1 GLITCH > MIX".
std::string text(const Path& path);
std::string upper(std::string s);

}  // namespace parampath
