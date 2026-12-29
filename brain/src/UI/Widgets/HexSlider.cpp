#include "HexSlider.hpp"
#include "Touch.hpp"

#include "UI/Theme.hpp"
#include "Common.hpp"
#include "Text.hpp"

#include <algorithm>

/// @file HexSlider.cpp
/// @brief The hexagonal slider drawn and played.

namespace widgets {

bool hexSlider(const char* id, ImVec2 size, float* value01, const char* valueText, const char* name, Side side)
{
    const bool labelled = name != nullptr && side != Side::none;
    const float labelW = Theme::px(34.0f);
    const float labelH = Theme::px(16.0f);

    ImGui::InvisibleButton(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();

    // carve the name strip off the chosen side; the hexagon lives in what remains
    ImVec2 hexMin = min;
    ImVec2 hexMax = max;
    ImVec2 labelMin = min;
    ImVec2 labelMax = max;
    if (labelled) {
        switch (side) {
        case Side::left:   hexMin.x += labelW; labelMax.x = min.x + labelW; break;
        case Side::right:  hexMax.x -= labelW; labelMin.x = max.x - labelW; break;
        case Side::top:    hexMin.y += labelH; labelMax.y = min.y + labelH; break;
        case Side::bottom: hexMax.y -= labelH; labelMin.y = max.y - labelH; break;
        case Side::none:   break;
        }
    }

    const touch::Finger* finger = touch::drag();   // a second finger, as well as the first
    const bool active = ImGui::IsItemActive() || finger;
    if (active) {
        const float y = finger ? finger->pos.y : ImGui::GetIO().MousePos.y;
        *value01 = std::clamp((hexMax.y - y) / std::max(1.0f, hexMax.y - hexMin.y), 0.0f, 1.0f);
    }
    const float t = std::clamp(*value01, 0.0f, 1.0f);

    const ImVec2 center((hexMin.x + hexMax.x) * 0.5f, (hexMin.y + hexMax.y) * 0.5f);
    const float radius = hexRadius(ImVec2(hexMax.x - hexMin.x, hexMax.y - hexMin.y));
    ImVec2 points[6];
    detail::hexPoints(center, radius, points);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddConvexPolyFilled(points, 6, Theme::ink(active ? Theme::touchedAlpha * 0.5f : Theme::idleAlpha));
    // fill from the bottom up to the value line, clipped to a horizontal band
    const float fillTop = hexMax.y - t * (hexMax.y - hexMin.y);
    if (t > 0.0f) {
        drawList->PushClipRect(ImVec2(hexMin.x, fillTop), ImVec2(hexMax.x, hexMax.y), true);
        drawList->AddConvexPolyFilled(points, 6, Theme::accent(Theme::enabledAlpha));
        drawList->PopClipRect();
    }
    drawList->AddPolyline(points, 6, Theme::ink(Theme::outlineAlpha), Theme::px(2.0f), ImDrawFlags_Closed);

    // value inside the hexagon, in two colours split at the fill line so it reads at any fill
    const ImVec2 textMin(hexMin.x, center.y - radius * 0.5f);
    const ImVec2 textMax(hexMax.x, center.y + radius * 0.5f);
    drawList->PushClipRect(hexMin, ImVec2(hexMax.x, fillTop), true);
    textCentered(textMin, textMax, valueText, Theme::px(13.0f), Theme::ink(Theme::textAlpha));
    drawList->PopClipRect();
    drawList->PushClipRect(ImVec2(hexMin.x, fillTop), hexMax, true);
    textCentered(textMin, textMax, valueText, Theme::px(13.0f), Theme::onEnabled());
    drawList->PopClipRect();
    if (labelled)
        textCentered(labelMin, labelMax, name, Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
    return active;
}

}  // namespace widgets
