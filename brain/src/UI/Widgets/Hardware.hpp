#pragma once

#include "imgui.h"

/// @file Hardware.hpp
/// @brief Controls drawn as a hardware panel's: key caps with an LED, and bat-lever toggles.

namespace widgets {

/// @brief A key cap's colour: the 303's light grey plastic, or the TD-3-MO's black.
enum class CapStyle { grey, black };

/// @brief A panel key: an LED above (lit while @p lit), the cap, its name printed under it.
/// @return @c true when tapped.
bool keyCap(const char* id, ImVec2 size, const char* label, bool lit, CapStyle style);

/// @brief A console's square key with its name on the cap; lit, it glows orange as the
///        console's power and solo keys do. @p text is the name's colour (0 for the usual).
/// @return @c true when tapped.
bool squareKey(const char* id, ImVec2 size, const char* label, bool lit, ImU32 text = 0, float fontSize = 11.0f);   ///< @p fontSize in design px

/// @brief A chrome bat-lever toggle on its hex nut, the name above and each position's name
///        beside it, the first position at the top. A tap moves it on, round to the first.
/// @param index In/out: the position, 0 .. @p count - 1.
/// @return @c true when it moved.
/// @param id    ImGui id.
/// @param size  The cell it fills.
/// @param label Its name, drawn above.
/// @param names Each position's name, @p count of them.
/// @param count How many positions.
bool toggleSwitch(const char* id, ImVec2 size, const char* label, const char* const* names, int count, int* index);

/// @brief Draw a chrome toggle seen from above (icons/switches): the round washer,
///        the hex nut, the bushing's hole, and the bat - a flared chrome stem ending in a ball -
///        thrown up (@p dir -1), down (+1) or standing at you (0). @p nutR: the nut's radius.
void chromeToggle(ImDrawList* draw, ImVec2 centre, float nutR, int dir);

/// @brief Draw a fluted black knob with a brushed aluminium cap and a white dot (the
///        Swarmatron's, icons/switches): skirt radius @p r, turned to @p t (0..1 over
///        270 degrees); @p big: a large cap (the F/SW knob).
void flutedKnob(ImDrawList* draw, ImVec2 centre, float r, float t, bool big = false);

}  // namespace widgets
