#pragma once

#include "imgui.h"

namespace widgets {

/// @brief A vertical panel slider in the style of a hardware synth front panel.
///
/// A thin travel slot with tick marks beside it and a wide cap riding on it, rather than
/// the filled bars used elsewhere in the app: a panel full of these reads as a row of
/// positions at a glance, which is the whole point of a layout like the Odyssey's.
///
/// @param id    ImGui id.
/// @param size  Area for the slider; the travel is its height.
/// @param value01 Value in [0, 1], bottom to top. Updated while dragged.
/// @param bipolar Draw the cap's trail from the centre rather than the bottom.
/// @return @c true while it is being dragged.
bool panelSlider(const char* id, ImVec2 size, float* value01, bool bipolar = false);

}  // namespace widgets
