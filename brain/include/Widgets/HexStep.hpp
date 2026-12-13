#pragma once

#include "imgui.h"

/// @file HexStep.hpp
/// @brief Hexagonal step cell for the x0x grid.

namespace widgets {

/// @brief The colours of a step cell.
struct StepColors {
    ImU32 off;       ///< Off step.
    ImU32 offAlt;    ///< Off step on alternate beats.
    ImU32 on;        ///< On step.
    ImU32 playhead;  ///< Playhead outline, and the fill of an on step under it.
    ImU32 mark;      ///< Mark on an on step with its own settings (off steps use the playhead colour).
};

/// @brief How a step cell is drawn.
struct StepLook {
    StepColors colors{};    ///< The track's colours.
    bool on = false;        ///< Step is active.
    bool playhead = false;  ///< Step is under the playhead this frame.
    bool grouped = false;   ///< Draw with the grouped (alternate beat) fill.
    bool selected = false;  ///< Step is being edited (its menu is open): outlined in the accent.
    bool tweaked = false;   ///< Step has its own tone settings: a small mark.
    float level = 1.0f;     ///< Hit level in [0, 1]: scales the "on" fill.
    int pieces = 1;         ///< Ratchet sub-hits: the hexagon is split into this many small ones.
};

/// @brief Hexagonal step cell.
/// @param id   ImGui id.
/// @param size Cell size in pixels.
/// @param look State to draw.
/// @return @c true on a tap release (toggle intent). The ImGui item is an invisible button, so the
///         caller can also query ImGui::IsItemActivated() etc. right after for its own gestures.
bool hexStep(const char* id, ImVec2 size, const StepLook& look);

/// @brief Draw a step hexagon (no interaction) at @p center with circumradius @p radius.
///        Used by @ref hexStep and wherever a step is shown larger, e.g. the step menu.
void drawStep(ImVec2 center, float radius, const StepLook& look, bool held);

}  // namespace widgets
