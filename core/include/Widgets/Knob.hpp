#pragma once

#include "imgui.h"

/// @file Knob.hpp
/// @brief A silver rotary knob in the style of the TB-303's.

namespace widgets {

/// @brief A silver knob over a 270-degree scale: the label above, the value below.
///
/// A finger dragged up turns it up and down turns it down, the way a pot is turned on a
/// touch screen; the whole knob's height is about a third of its travel, so fine settings
/// are a short drag and the full sweep a long one.
/// @param id    ImGui id.
/// @param size  The cell it fills, label and value included.
/// @param value In/out, 0..1.
/// @param label Drawn above, e.g. "CUT OFF FREQ".
/// @param text  Drawn below, e.g. "820 Hz".
/// @return @c true on every frame the value changed.
bool knob(const char* id, ImVec2 size, float* value, const char* label, const char* text);

}  // namespace widgets
