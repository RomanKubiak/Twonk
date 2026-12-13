#pragma once

#include "imgui.h"

/// @file BipolarSlider.hpp
/// @brief Horizontal touch slider for a signed amount, filled from the centre.

namespace widgets {

/// @brief Horizontal slider over [-1, 1] that fills from the centre towards the value, for
///        modulation amounts (left = inverted, centre = no influence, right = full).
/// @param id      ImGui id.
/// @param size    Slider size in pixels.
/// @param value   In/out value in [-1, 1]; updated while the finger is down. It snaps to 0 near
///                the centre so "off" is easy to hit on the touch panel.
/// @return @c true on every frame the finger is down (so the caller writes the parameter).
bool bipolarSlider(const char* id, ImVec2 size, float* value);

}  // namespace widgets
