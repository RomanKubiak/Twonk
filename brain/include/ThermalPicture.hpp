#pragma once

#include "ThermalPartials.hpp"

#include "imgui.h"

/// @file ThermalPicture.hpp
/// @brief The thermal camera's picture, drawn.

namespace thermal {

/// @brief A temperature's colour between @p low and @p high: black, violet, red, orange, pale yellow.
ImU32 colour(float c, float low, float high);

/// @brief The scale a picture is drawn on: from its coldest, over at least four degrees.
void range(const ThermalPartials::Picture& p, float& low, float& high);

/// @brief The picture with its pixels run together, in the window's draw list.
void draw(const ThermalPartials::Picture& p, ImVec2 pos, float side);

}  // namespace thermal
