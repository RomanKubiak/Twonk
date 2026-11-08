#pragma once

#include "imgui.h"

/// @file Fader.hpp
/// @brief Vertical channel fader.

namespace widgets {

/// @brief Vertical fader. The value follows the finger's movement rather than jumping to where it
///        landed, so touching a fader does not change the level.
/// @param id      ImGui id.
/// @param size    Fader size in pixels.
/// @param value01 In/out value in [0, 1], 1 at the top; updated while the finger moves.
/// @return @c true while the finger is moving it (so the caller writes the parameter).
bool fader(const char* id, ImVec2 size, float* value01);

}  // namespace widgets
