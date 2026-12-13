#pragma once

#include "imgui.h"

/// @file HexSlider.hpp
/// @brief Hexagonal fill slider with an optional name on one side.

namespace widgets {

/// @brief Where a control's name label sits relative to it.
enum class Side { none, left, right, top, bottom };

/// @brief Hexagonal fill slider: slide up/down over the hexagon to fill it from the bottom, with
///        the value drawn inside and an optional name on one side.
/// @param id        ImGui id.
/// @param size      Cell size in pixels (includes the name strip).
/// @param value01   In/out normalized value in [0, 1]; updated while the finger is down.
/// @param valueText Short text drawn centred inside the hexagon.
/// @param name      Name label, or nullptr for none.
/// @param side      Which side of the hexagon the name sits on.
/// @return @c true on every frame the finger is down (so the caller writes the parameter).
bool hexSlider(const char* id, ImVec2 size, float* value01, const char* valueText, const char* name, Side side);

}  // namespace widgets
