#include "Widgets/PanelSlider.hpp"

#include "Theme.hpp"

#include <algorithm>

namespace {

// The instrument's own colours rather than the theme's: the ARP's brown slider
// caps, which is the point of laying the page out like its panel. The cap is a
// lozenge - a hexagon drawn out sideways - as it is on the hardware, so a row of
// them reads as positions even at this size.
constexpr ImU32 capFill = IM_COL32(168, 106, 58, 255);    ///< the cap's face
constexpr ImU32 capTop = IM_COL32(205, 143, 94, 255);     ///< its lit upper bevel
constexpr ImU32 capEdge = IM_COL32(94, 54, 26, 255);      ///< its outline
constexpr ImU32 capMark = IM_COL32(247, 233, 219, 255);   ///< the line across its middle
constexpr ImU32 trailFill = IM_COL32(168, 106, 58, 120);  ///< how far it has travelled

}  // namespace

namespace widgets {

bool panelSlider(const char* id, ImVec2 size, float* value01, bool bipolar)
{
    ImGui::InvisibleButton(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const bool active = ImGui::IsItemActive();

    const float capH = std::max(Theme::px(12.0f), size.y * 0.075f);
    const float top = min.y + capH * 0.5f;
    const float bottom = max.y - capH * 0.5f;
    const float travel = std::max(1.0f, bottom - top);

    if (active) {
        const float y = ImGui::GetIO().MousePos.y;
        *value01 = std::clamp((bottom - y) / travel, 0.0f, 1.0f);
    }
    const float v = std::clamp(*value01, 0.0f, 1.0f);
    const float y = bottom - v * travel;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float cx = (min.x + max.x) * 0.5f;

    // the travel slot
    const float slotW = std::max(Theme::px(3.0f), size.x * 0.10f);
    draw->AddRectFilled(ImVec2(cx - slotW * 0.5f, top), ImVec2(cx + slotW * 0.5f, bottom),
                        Theme::ink(Theme::groupAlpha), slotW * 0.5f);

    // tick marks either side, as the panel is printed
    const int ticks = 5;
    const float tickW = size.x * 0.22f;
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
                            trailFill, slotW * 0.5f);

    // the cap: a lozenge, pointed at both ends like the hardware's
    const float capW = size.x * 0.82f;
    const float bevel = std::min(capW * 0.26f, capH * 0.9f);
    const float halfW = capW * 0.5f;
    const float halfH = capH * 0.5f;
    const ImVec2 hull[6] = {
        ImVec2(cx - halfW,         y),
        ImVec2(cx - halfW + bevel, y - halfH),
        ImVec2(cx + halfW - bevel, y - halfH),
        ImVec2(cx + halfW,         y),
        ImVec2(cx + halfW - bevel, y + halfH),
        ImVec2(cx - halfW + bevel, y + halfH),
    };
    draw->AddConvexPolyFilled(hull, 6, active ? capTop : capFill);
    // the upper half catches the light, which is what gives it its shape
    const ImVec2 lit[4] = {hull[0], hull[1], hull[2], hull[3]};
    draw->AddConvexPolyFilled(lit, 4, capTop);
    draw->AddPolyline(hull, 6, capEdge, Theme::px(1.0f), ImDrawFlags_Closed);
    draw->AddLine(ImVec2(cx - halfW + bevel, y), ImVec2(cx + halfW - bevel, y), capMark,
                  std::max(1.0f, Theme::px(1.3f)));
    return active;
}

}  // namespace widgets
