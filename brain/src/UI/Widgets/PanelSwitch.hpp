#pragma once

#include "imgui.h"

/// @file PanelSwitch.hpp
/// @brief The multi-position switch under a panel slider.

namespace widgets {

/// @brief The small multi-position switch that sits under a panel slider.
///
/// On the hardware these are two-position slide switches with their choices printed above
/// and below. Here the body shows the choice it is on, with a nub to one side standing in
/// for the lever, and a tap moves to the next one - which also covers the switches that
/// have more than two positions.
///
/// @param id      ImGui id.
/// @param size    Area for the switch.
/// @param label   Caption drawn under it, or nullptr.
/// @param options Option names, @p count of them.
/// @param count   How many options.
/// @param index   Which one is selected; advanced on a tap.
/// @return @c true if it moved.
bool panelSwitch(const char* id, ImVec2 size, const char* label, const char* const* options,
                 int count, int* index);

}  // namespace widgets
