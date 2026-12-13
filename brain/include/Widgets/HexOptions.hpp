#pragma once

#include "imgui.h"

/// @file HexOptions.hpp
/// @brief The track's hexagon: its name, in the track's colours, and the way into its options.

namespace widgets {

/// @brief How a track hexagon is drawn.
struct HeaderLook {
    const char* title = "";     ///< Large text, e.g. the sound's short name "BD".
    const char* subtitle = "";  ///< Small text under it, e.g. the machine's short name "808".
    bool open = false;          ///< The track's options are open.
    bool flagged = false;       ///< Draw a small mark (the track is muted).
    ImU32 fill = 0;             ///< Hexagon colour.
    ImU32 text = 0;             ///< Text colour.
};

/// @brief Solid hexagon naming a track; colours swap while its options are open.
/// @param id   ImGui id.
/// @param size Hexagon cell size in pixels.
/// @param look What to draw.
/// @return @c true on a tap release.
bool hexOptions(const char* id, ImVec2 size, const HeaderLook& look);

}  // namespace widgets
