#pragma once

#include "imgui.h"

/// @file IconButton.hpp
/// @brief Icon-only touch button.

namespace widgets {

/// @brief Glyph drawn by @ref widgets::iconButton.
enum class Icon { play, pause, stop, open, save };

/// @brief Draw a glyph centred on @p center, about 2 * @p half across.
void drawIcon(ImVec2 center, float half, Icon icon, ImU32 color);

/// @brief Icon-only touch button.
/// @return @c true on a tap release.
bool iconButton(const char* id, Icon icon, ImVec2 size, bool enabled = false);

}  // namespace widgets
