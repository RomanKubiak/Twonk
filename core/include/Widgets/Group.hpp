#pragma once

#include "imgui.h"

/// @file Group.hpp
/// @brief A titled boundary drawn around a group of widgets.

namespace widgets {

/// @brief Draw a rounded boundary with a name in its top-left, around a region of widgets.
/// @param pos  Top-left of the group box in pixels.
/// @param size Group box size in pixels.
/// @param name Title drawn at the top-left.
/// @return The inner content rectangle (x,y = top-left, z,w = bottom-right) the caller lays widgets
///         into, inset for the border and the title.
ImVec4 groupBox(ImVec2 pos, ImVec2 size, const char* name);

}  // namespace widgets
