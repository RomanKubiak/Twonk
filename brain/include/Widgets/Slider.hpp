#pragma once

#include "imgui.h"

/// @file Slider.hpp
/// @brief Horizontal touch slider.

namespace widgets {

/// @brief Horizontal touch slider. Touch or drag anywhere on the track to set the value.
/// @param id       ImGui id.
/// @param size     Slider size in pixels.
/// @param value01  In/out normalized value in [0, 1]; updated while the finger is down.
/// @return @c true on every frame the finger is down (so the caller writes the parameter).
bool slider(const char* id, ImVec2 size, float* value01);

}  // namespace widgets
