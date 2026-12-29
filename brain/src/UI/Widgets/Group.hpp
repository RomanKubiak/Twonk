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

/// @brief A section tinted in @p colour, its title on a strip of it: a function keeps its colour
///        wherever it is (a filter is cyan), so a glance finds it.
/// @return The room inside, as @ref groupBox.
ImVec4 colourBox(ImVec2 pos, ImVec2 size, const char* name, ImU32 colour);

/// @brief The colours of @ref colourBox, by function.
namespace colours {
constexpr ImU32 filter = IM_COL32(46, 196, 214, 255);   ///< filters
constexpr ImU32 envelope = IM_COL32(60, 200, 140, 255);   ///< envelopes
}  // namespace colours

}  // namespace widgets
