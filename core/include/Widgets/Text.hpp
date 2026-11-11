#pragma once

#include "imgui.h"

/// @file Text.hpp
/// @brief Text measuring and drawing helpers shared by the widgets.

namespace widgets {

ImVec2 textSize(const char* text, float fontSize);  ///< @brief Measure @p text.
void text(ImVec2 pos, const char* text, float fontSize, ImU32 color);  ///< @brief Draw text at @p pos.
void textCentered(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color);  ///< @brief Centre text in a box.
void textLeft(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color);  ///< @brief Left-align text in a box.
/// @brief Text turned 90 degrees, reading bottom to top, centred in a box; cut to fit its height.
void textVertical(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color);

}  // namespace widgets
