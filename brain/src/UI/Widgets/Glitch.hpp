#pragma once

#include "imgui.h"

/// @file Glitch.hpp
/// @brief The glitch look: neon on a near-black plate, scanlines, text whose colours split, and
///        bands of the picture that tear sideways now and then. The telepathy plugin's look, and
///        the strip screen's mixer and the X/Y pad.
namespace widgets::glitch {

constexpr ImU32 plate = IM_COL32(10, 8, 16, 255);       ///< the background
constexpr ImU32 panel = IM_COL32(20, 16, 30, 255);      ///< a raised part of it
/// @name The neon on it
/// @{
constexpr ImU32 pink = IM_COL32(255, 60, 200, 255);
constexpr ImU32 cyan = IM_COL32(40, 230, 255, 255);
constexpr ImU32 lime = IM_COL32(170, 255, 60, 255);
constexpr ImU32 purple = IM_COL32(170, 90, 255, 255);
constexpr ImU32 amber = IM_COL32(255, 176, 40, 255);
/// @}

/// @brief @p colour at @p alpha (0..1).
ImU32 alpha(ImU32 colour, float alpha);

/// @brief The ink and background for the theme's widgets inside the look (Theme::PaletteScope).
ImVec4 inkColour();
ImVec4 plateColour();

/// @brief Dark lines across @p min..@p max every few pixels, as on a tube.
void scanlines(ImDrawList* d, ImVec2 min, ImVec2 max, float strength = 1.0f);

/// @brief Bands across @p min..@p max that flash sideways, @p amount 0..1 of how many and how
///        far; changes about fifteen times a second. In @p colour, faint.
void tears(ImDrawList* d, ImVec2 min, ImVec2 max, float amount, ImU32 colour, int seed = 0);

/// @brief A neon frame: a soft glow and a sharp line.
void frame(ImDrawList* d, ImVec2 min, ImVec2 max, ImU32 colour, float rounding = 0.0f);

/// @brief Text centred in the box with a red copy to one side and a cyan one to the other.
void text(ImVec2 min, ImVec2 max, const char* label, float size, ImU32 colour, float split = 1.0f);

/// @brief A steady hash of two numbers, 0..1, for the look's choices.
float noise(int a, int b);

}  // namespace widgets::glitch
