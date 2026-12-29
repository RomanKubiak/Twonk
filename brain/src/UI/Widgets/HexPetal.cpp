#include "HexPetal.hpp"

#include "UI/Theme.hpp"
#include "Common.hpp"
#include "Text.hpp"

#include <algorithm>

/// @file HexPetal.cpp
/// @brief The hexagon petal drawn.

namespace widgets {

void hexPetal(ImVec2 center, float radius, const PetalLook& look)
{
    ImVec2 points[6];
    detail::hexPoints(center, radius * 0.95f, points);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddConvexPolyFilled(points, 6, Theme::background());
    drawList->AddConvexPolyFilled(points, 6, Theme::ink(look.active ? Theme::touchedAlpha * 0.5f : Theme::idleAlpha * 1.5f));

    const float top = center.y - radius;
    const float bottom = center.y + radius;
    bool overMiddle = false;  // the fill covers the value text: draw it in the contrast colour
    float y0 = 0.0f, y1 = 0.0f;
    if (look.bipolar) {
        const float v = std::clamp(look.value, -1.0f, 1.0f);
        y0 = std::min(center.y, center.y - v * radius);
        y1 = std::max(center.y, center.y - v * radius);
        overMiddle = v > 0.25f || v < -0.25f;
        // the zero line, so "no change" reads at a glance
        drawList->AddLine(ImVec2(center.x - radius * 0.55f, center.y), ImVec2(center.x + radius * 0.55f, center.y),
                          Theme::ink(Theme::outlineAlpha), Theme::px(1.5f));
    } else {
        const float t = std::clamp(look.value, 0.0f, 1.0f);
        y0 = bottom - t * (bottom - top);
        y1 = bottom;
        overMiddle = t >= 0.5f;
    }
    if (y1 > y0) {
        drawList->PushClipRect(ImVec2(center.x - radius, y0), ImVec2(center.x + radius, y1), true);
        drawList->AddConvexPolyFilled(points, 6, Theme::accent(look.active ? Theme::enabledAlpha : Theme::enabledAlpha * 0.75f));
        drawList->PopClipRect();
    }
    drawList->AddPolyline(points, 6, look.changed ? Theme::accent(Theme::enabledAlpha) : Theme::ink(Theme::outlineAlpha),
                          Theme::px(look.changed ? 2.5f : 2.0f), ImDrawFlags_Closed);

    const float w = radius * 0.8f;
    textCentered(ImVec2(center.x - w, center.y - radius * 0.62f), ImVec2(center.x + w, center.y - radius * 0.26f),
                 look.label, Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
    textCentered(ImVec2(center.x - w, center.y - radius * 0.22f), ImVec2(center.x + w, center.y + radius * 0.34f),
                 look.valueText, Theme::px(17.0f), overMiddle ? Theme::onEnabled() : Theme::ink(Theme::textAlpha));
}

}  // namespace widgets
