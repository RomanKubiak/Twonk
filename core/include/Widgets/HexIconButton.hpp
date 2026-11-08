#pragma once

#include "Widgets/IconButton.hpp"

#include "imgui.h"

/// @file HexIconButton.hpp
/// @brief Hexagonal icon-only touch button.

namespace widgets {

/// @brief Hexagonal icon-only touch button.
/// @param id     ImGui id.
/// @param icon   Glyph to draw.
/// @param size   Cell size in pixels.
/// @param active Draw in the accent colour (e.g. while a save is being written).
/// @return @c true on a tap release.
bool hexIconButton(const char* id, Icon icon, ImVec2 size, bool active = false);

}  // namespace widgets
