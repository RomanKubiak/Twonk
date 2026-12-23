#pragma once

#include "CellRack.hpp"
#include "imgui.h"

/// @file CellPanelView.hpp
/// @brief Draws a cell's panel (CellUi) with the app's widgets.

namespace cellpanel {

/// @brief Draw slot @p panel's panel in the rectangle at @p pos, @p size: the JSON's page (a
///        plain one in rows of boxes, or a front panel scaled to fit), the Lua's drawing, or the
///        panel made from the parameters; while the cell has never been ready, a line saying so.
///        The pages' tabs above it when there are several, a script's error under it.
///        @p rack: its rack strip instead (CellUi::hasRack).
void draw(CellRack::Panel& panel, ImVec2 pos, ImVec2 size, bool rack = false);

}  // namespace cellpanel
