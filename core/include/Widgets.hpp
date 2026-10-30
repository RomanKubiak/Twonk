#pragma once

#include "imgui.h"

/// @brief Touch widgets drawn with the @ref Theme ink/opacity scheme.
///
/// They fire on release and only when the finger did not move further than a small slop, so a drag
/// can scroll without toggling.
class Widgets {
public:
    /// @brief Glyph drawn by @ref iconButton.
    enum class Icon { play, pause, stop };

    /// @brief Labelled touch button.
    /// @param id       ImGui id.
    /// @param label    Text drawn on the button.
    /// @param size     Button size in pixels.
    /// @param enabled  Draw in the "on" state.
    /// @param disabled Draw greyed out and ignore taps.
    /// @return @c true on a tap release.
    static bool button(const char* id, const char* label, ImVec2 size, bool enabled = false, bool disabled = false);

    /// @brief Icon-only touch button.
    /// @return @c true on a tap release.
    static bool iconButton(const char* id, Icon icon, ImVec2 size, bool enabled = false);

    /// @brief Hexagonal step cell.
    /// @param id       ImGui id.
    /// @param size     Cell size in pixels.
    /// @param on       Step is active.
    /// @param playhead Step is under the playhead this frame.
    /// @param grouped  Draw with the grouped fill.
    /// @return @c true on a tap release (toggle intent).
    static bool hexStep(const char* id, ImVec2 size, bool on, bool playhead, bool grouped);

    /// @brief Outlined hexagon opening a track's options; solid while open.
    /// @param id      ImGui id.
    /// @param size    Hexagon cell size in pixels.
    /// @param open    Options panel is currently open.
    /// @param label   Short label inside the hexagon.
    /// @param flagged Draw a small accent mark.
    /// @return @c true on a tap release.
    static bool hexOptions(const char* id, ImVec2 size, bool open, const char* label, bool flagged);

    /// @brief Hexagon radius that fits @p size.
    static float hexRadius(ImVec2 size);

    /// @brief Draw a filled hexagon marker.
    static void hexMarker(ImVec2 center, float radius, ImU32 fill);

    /// @brief "-  value  +" stepper control.
    /// @return -1, 0 or +1 for the decrement, no-op or increment tap.
    static int stepper(const char* id, const char* value, ImVec2 size);

    static ImVec2 textSize(const char* text, float fontSize);  ///< @brief Measure @p text.
    static void text(ImVec2 pos, const char* text, float fontSize, ImU32 color);  ///< @brief Draw text at @p pos.
    static void textCentered(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color);  ///< @brief Centre text in a box.
    static void textLeft(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color);  ///< @brief Left-align text in a box.

    /// @brief Whether the ImGui item just activated was a tap (release within the slop), not a drag.
    static bool isTap();
};
