#pragma once

#include "imgui.h"

#include <string>

/// @file Neon.hpp
/// @brief The neon panels' look for what the core draws itself: the night, the glow and the five by five letters of
///        src/CELLS/runtime/neon.lua, for the ACID LAMA and the POLY page's sequencer.

namespace widgets {

/// @brief A drawing with coordinates of its own, fitted into a place on the screen.
class Neon {
public:
    /// @name The palette, neon.lua's
    /// @{
    static constexpr ImU32 night = IM_COL32(7, 7, 20, 255), white = IM_COL32(244, 240, 255, 255), dim = IM_COL32(138, 134, 184, 255);
    static constexpr ImU32 pink = IM_COL32(255, 43, 214, 255), cyan = IM_COL32(33, 230, 255, 255), blue = IM_COL32(61, 125, 255, 255), violet = IM_COL32(138, 91, 255, 255);
    static constexpr ImU32 red = IM_COL32(255, 46, 85, 255), orange = IM_COL32(255, 138, 31, 255), yellow = IM_COL32(255, 226, 52, 255), green = IM_COL32(61, 255, 110, 255);
    /// @}
    static ImU32 tint(ImU32 c, float a);               ///< @brief @p c at @p a of its alpha.
    /// @brief From @p a (@p x 0) to @p b (1), the alpha too.
    static ImU32 mix(ImU32 a, ImU32 b, float x);
    static float share(int k);                         ///< @brief 0..1, the same for the same @p k: chance that holds still.

    /// @brief @p w by @p h units into the place, in its middle.
    void fit(ImVec2 pos, ImVec2 size, float w, float h);
    /// @brief The pixel at a place in units.
    ImVec2 at(float x, float y) const { return ImVec2(origin.x + x * s * wide, origin.y + y * s); }
    /// @brief A length in pixels, not stretched: heights, line widths, letters.
    float px(float v) const { return v * s; }
    float across(float w) const { return w * s * wide; }   ///< @brief A width in pixels.
    /// @brief The same scale, its x stretched @p by from @p x on: a panel as wide as the page however low it is.
    void stretch(float x, float by) { origin.x += x * s * (wide - by); wide = by; }
    Neon round(float x) const { Neon n = *this; n.origin.x = at(x, 0).x - x * s; n.wide = 1.0f; return n; }   ///< @brief Not stretched, about @p x.
    ImVec2 under(ImVec2 screen) const { return ImVec2((screen.x - origin.x) / (s * wide), (screen.y - origin.y) / s); }   ///< @brief The unit at a pixel.

    /// @brief A plain rectangle.
    void fill(float x, float y, float w, float h, ImU32 c) const { dl->AddRectFilled(at(x, y), at(x + w, y + h), c); }
    /// @brief A rectangle's outline, @p thick units; @p glow units of light round it, 0 for none.
    void frame(float x, float y, float w, float h, ImU32 c, float thick = 2.0f, float glow = 0.0f) const;
    /// @brief A line, as @ref frame draws its sides.
    void line(float x1, float y1, float x2, float y2, ImU32 c, float thick = 2.0f, float glow = 0.0f) const;
    void path(const ImVec2* points, int count, ImU32 c, float thick, float glow, bool closed = false) const;   ///< @brief Points in pixels (@ref at).
    /// @brief Letters of square pixels in x..x+w, their middle at @p y; @p dot units a pixel, or less to fit.
    void write(const std::string& text, float x, float y, float w, float dot, ImU32 c, int align = 0, float glow = 0.0f) const;
    /// @brief The same with its red and its blue pulled apart, as a tape that slips.
    void torn(const std::string& text, float x, float y, float w, float dot, ImU32 c, float apart, int align = -1) const;
    /// @brief A dark plate with a frame in @p c; @p lit filled with it and glowing.
    void box(float x, float y, float w, float h, ImU32 c, bool lit = false) const;
    void group(const char* title, float x, float y, float w, float h, ImU32 c) const;   ///< @brief A box with its name along the top.

    /// @brief A box to tap, with a word in it. @return tapped.
    bool button(const char* id, const std::string& label, float x, float y, float w, float h, ImU32 c, bool lit, float dot = 3.0f, bool can = true) const;
    /// @brief < word >: @return -1, 0 or 1 for the side tapped (the word itself: 1).
    int stepper(const char* id, const std::string& word, float x, float y, float w, float h, ImU32 c, float dot = 2.5f) const;
    /// @brief A round knob in dots, its name over it and @p text under it, @p v 0..1. @return whether it was turned; two taps
    ///        put it at @p def.
    bool knob(const char* id, const char* label, const std::string& text, float x, float y, float r, ImU32 c, float& v, float def, float room = 0.0f) const;   // room: how wide its words may be
    /// @brief A knob's touches without its picture: drawn up or down over @p reach units (from one end to the other), the
    ///        wheel, two taps for @p def. @p held: whether a finger is on it. @return whether it was turned.
    bool turn(const char* id, float x, float y, float r, float& v, float def, float reach, bool& held) const;
    /// @brief A bar to draw along. @return whether it was moved.
    bool bar(const char* id, const std::string& label, float x, float y, float w, float h, ImU32 c, float& v) const;
    /// @brief Dark lines a pixel high, every fourth pixel, @p alpha dark (0..1): a tube's picture.
    void scanlines(float x, float y, float w, float h, float alpha = 0.10f) const;

    ImDrawList* dl = nullptr;   ///< where it draws: the window's, from @ref fit on (not owned)
    ImVec2 origin{};   ///< the pixel at 0, 0
    /// @brief Pixels a unit.
    float s = 1.0f, wide = 1.0f;   ///< how many times that across
};

}  // namespace widgets
