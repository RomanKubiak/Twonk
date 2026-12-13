#pragma once

#include "imgui.h"

/// @file Button.hpp
/// @brief Labelled rectangular touch button.

namespace widgets {

/// @brief Labelled touch button.
/// @param id       ImGui id.
/// @param label    Text drawn on the button.
/// @param size     Button size in pixels.
/// @param enabled  Draw in the "on" state.
/// @param disabled Draw greyed out and ignore taps.
/// @return @c true on a tap release.
bool button(const char* id, const char* label, ImVec2 size, bool enabled = false, bool disabled = false);

}  // namespace widgets
