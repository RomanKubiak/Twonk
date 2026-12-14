#pragma once

#include "imgui.h"

/// @file HexPetal.hpp
/// @brief One value hexagon of a hex flower menu (draw only; the menu does the hit-testing).

namespace widgets {

/// @brief How a petal is drawn.
struct PetalLook {
    const char* label = "";      ///< Name drawn in the upper part, e.g. "PITCH".
    const char* valueText = "";  ///< Value drawn in the middle, e.g. "+3".
    float value = 0.0f;          ///< Fill: [0, 1] from the bottom, or [-1, 1] from the middle if bipolar.
    bool bipolar = false;        ///< Fill from the horizontal middle line up (positive) or down.
    bool active = false;         ///< Being dragged.
    bool changed = false;        ///< Differs from its default: the outline is drawn in the accent.
};

/// @brief Draw a value petal: a pointy-top hexagon at @p center with circumradius @p radius.
void hexPetal(ImVec2 center, float radius, const PetalLook& look);

}  // namespace widgets
