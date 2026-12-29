#include "PanelSlider.hpp"
#include "Touch.hpp"

#include "UI/Theme.hpp"
#include "Text.hpp"

#include <algorithm>
#include <iterator>

/// @file PanelSlider.cpp
/// @brief The panel slider and its caps.

namespace {

/// The instrument's own cap colours rather than the theme's. Taken off a photograph of the
/// panel, which is the point of laying the page out like one.
struct Cap {
    ImU32 face;
    ImU32 lit;    ///< the upper half, which catches the light
    ImU32 edge;
    ImU32 mark;   ///< the stripe across the middle
};

constexpr Cap caps[] = {
    {IM_COL32( 58, 107, 165, 255), IM_COL32( 86, 141, 200, 255), IM_COL32( 26,  56,  95, 255), IM_COL32(222, 234, 248, 255)},  // blue
    {IM_COL32( 42, 122, 110, 255), IM_COL32( 68, 158, 143, 255), IM_COL32( 18,  66,  59, 255), IM_COL32(220, 242, 237, 255)},  // teal
    {IM_COL32(226, 141, 118, 255), IM_COL32(243, 174, 155, 255), IM_COL32(150,  76,  56, 255), IM_COL32(255, 240, 234, 255)},  // salmon
    {IM_COL32(226, 191,  72, 255), IM_COL32(243, 213, 118, 255), IM_COL32(146, 116,  22, 255), IM_COL32(255, 249, 229, 255)},  // yellow
    // The hardware's white caps sit on a black panel; on a light one they need to be
    // a good deal darker to read as a cap at all.
    {IM_COL32(146, 143, 136, 255), IM_COL32(178, 175, 168, 255), IM_COL32( 86,  84,  79, 255), IM_COL32(246, 245, 242, 255)},  // grey
    {IM_COL32(186,  58,  47, 255), IM_COL32(214,  88,  74, 255), IM_COL32(112,  28,  22, 255), IM_COL32(255, 230, 226, 255)},  // red
};

const Cap& capFor(widgets::CapColour c)
{
    const auto i = static_cast<std::size_t>(c);
    return caps[i < std::size(caps) ? i : 0];
}

/// @brief The same colour at a different opacity, for the travelled part of the slot.
ImU32 faded(ImU32 colour, int alpha)
{
    return (colour & 0x00FFFFFFu) | (static_cast<ImU32>(alpha) << 24);
}

}  // namespace

namespace widgets {

bool panelSlider(const char* id, ImVec2 size, float* value01, CapColour colour, bool bipolar,
                 const char* valueText)
{
    ImGui::InvisibleButton(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const touch::Finger* finger = touch::drag();   // a second finger, as well as the first
    const bool active = ImGui::IsItemActive() || finger;

    // A tall cap, as the hardware has: the lever stands up off the panel, so it is
    // much taller than it is wide.
    const float capW = std::min(size.x * 0.46f, Theme::px(17.0f));
    const float capH = std::max(Theme::px(22.0f), capW * 1.9f);
    const float top = min.y + capH * 0.5f;
    const float bottom = max.y - capH * 0.5f;
    const float travel = std::max(1.0f, bottom - top);

    if (active) {
        const float y = finger ? finger->pos.y : ImGui::GetIO().MousePos.y;
        *value01 = std::clamp((bottom - y) / travel, 0.0f, 1.0f);
    }
    const float v = std::clamp(*value01, 0.0f, 1.0f);
    const float y = bottom - v * travel;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float cx = (min.x + max.x) * 0.5f;
    const Cap& cap = capFor(colour);

    // the travel slot
    const float slotW = std::max(Theme::px(3.0f), size.x * 0.09f);
    draw->AddRectFilled(ImVec2(cx - slotW * 0.5f, top), ImVec2(cx + slotW * 0.5f, bottom),
                        Theme::ink(Theme::groupAlpha), slotW * 0.5f);

    // tick marks either side, as the panel is printed
    const int ticks = 4;
    const float tickW = size.x * 0.20f;
    for (int i = 0; i <= ticks; ++i) {
        const float ty = top + travel * static_cast<float>(i) / static_cast<float>(ticks);
        const ImU32 col = Theme::ink(i == 0 || i == ticks ? Theme::outlineAlpha : Theme::idleAlpha * 1.6f);
        draw->AddLine(ImVec2(cx - slotW * 0.5f - tickW, ty), ImVec2(cx - slotW * 0.5f - Theme::px(1.0f), ty), col, 1.0f);
        draw->AddLine(ImVec2(cx + slotW * 0.5f + Theme::px(1.0f), ty), ImVec2(cx + slotW * 0.5f + tickW, ty), col, 1.0f);
    }

    // how far the cap has travelled, from the bottom or from the centre
    const float fromY = bipolar ? (top + bottom) * 0.5f : bottom;
    if (std::abs(y - fromY) > 1.0f)
        draw->AddRectFilled(ImVec2(cx - slotW * 0.5f, std::min(y, fromY)),
                            ImVec2(cx + slotW * 0.5f, std::max(y, fromY)),
                            faded(cap.face, 150), slotW * 0.5f);

    // the cap: a tall lozenge, tapered top and bottom
    const float halfW = capW * 0.5f;
    const float halfH = capH * 0.5f;
    const float bevel = halfW * 0.85f;
    const ImVec2 hull[6] = {
        ImVec2(cx,         y - halfH),
        ImVec2(cx + halfW, y - halfH + bevel),
        ImVec2(cx + halfW, y + halfH - bevel),
        ImVec2(cx,         y + halfH),
        ImVec2(cx - halfW, y + halfH - bevel),
        ImVec2(cx - halfW, y - halfH + bevel),
    };
    draw->AddConvexPolyFilled(hull, 6, active ? cap.lit : cap.face);
    // the upper half catches the light, which is what gives the cap its shape
    const ImVec2 upper[4] = {hull[5], hull[0], hull[1], ImVec2(cx + halfW, y)};
    const ImVec2 upperFull[5] = {upper[0], upper[1], upper[2], upper[3], ImVec2(cx - halfW, y)};
    draw->AddConvexPolyFilled(upperFull, 5, cap.lit);
    draw->AddPolyline(hull, 6, cap.edge, Theme::px(1.0f), ImDrawFlags_Closed);
    draw->AddLine(ImVec2(cx - halfW + Theme::px(1.0f), y), ImVec2(cx + halfW - Theme::px(1.0f), y),
                  cap.mark, std::max(1.0f, Theme::px(1.4f)));

    // The reading rides with the cap and swaps sides at the half-way point, so it is
    // always over the slot rather than hanging off an end.
    if (valueText != nullptr) {
        const float font = Theme::baseFontSize * 0.60f;
        const ImVec2 textSz = textSize(valueText, font);
        const bool below = v > 0.5f;
        const float ty = below ? y + halfH + Theme::px(2.0f)
                               : y - halfH - Theme::px(2.0f) - textSz.y;
        const ImVec2 a(cx - textSz.x * 0.5f - Theme::px(2.0f), ty - Theme::px(1.0f));
        const ImVec2 b(cx + textSz.x * 0.5f + Theme::px(2.0f), ty + textSz.y + Theme::px(1.0f));
        draw->AddRectFilled(a, b, Theme::background(), Theme::px(2.0f));
        text(ImVec2(cx - textSz.x * 0.5f, ty), valueText, font, Theme::ink(Theme::textAlpha));
    }
    return active;
}

}  // namespace widgets
