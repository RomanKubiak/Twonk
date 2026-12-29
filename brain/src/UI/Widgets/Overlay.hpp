#pragma once

#include "imgui.h"

/// @file Overlay.hpp
/// @brief Full-view dimmed overlay with a centred panel: the pattern every picker uses.

namespace widgets {

/// @brief Open a dimmed full-view overlay with a centred panel, a title and CLOSE.
///
/// Tapping outside the panel closes it, as does CLOSE; both clear @p open.
///
/// @param id    ImGui id for the child window.
/// @param pos   Top-left of the view to cover.
/// @param size  Size of the view to cover.
/// @param title Shown at the top left of the panel.
/// @param open  Cleared when the overlay should close.
/// @return The panel's content rect as (minX, minY, maxX, maxY), below the title.
/// @note Opens a child window: the caller must call ImGui::EndChild().
ImVec4 beginOverlay(const char* id, ImVec2 pos, ImVec2 size, const char* title, bool& open);

}  // namespace widgets
