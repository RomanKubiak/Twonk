#pragma once

#include "imgui.h"

#include <string>

/// @file Text.hpp
/// @brief Text measuring and drawing helpers shared by the widgets.

namespace widgets {

ImVec2 textSize(const char* text, float fontSize);  ///< @brief Measure @p text.
void text(ImVec2 pos, const char* text, float fontSize, ImU32 color);  ///< @brief Draw text at @p pos.
/// @brief @p text as it fits @p room pixels: whole, or cut and ended with "...".
std::string fitted(const char* text, float fontSize, float room);
void textCentered(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color);  ///< @brief Centre text in a box (cut with "..." when it is wider).
void textLeft(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color);  ///< @brief Left-align text in a box.
/// @brief Text turned 90 degrees, reading bottom to top, centred in a box; cut to fit its height.
void textVertical(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color);

}  // namespace widgets
