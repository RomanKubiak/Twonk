#include "HexIconButton.hpp"

#include "UI/Theme.hpp"
#include "Common.hpp"

#include <algorithm>

/// @file HexIconButton.cpp
/// @brief The hexagonal icon button.

namespace widgets {

bool hexIconButton(const char* id, Icon icon, ImVec2 size, bool active)
{
    const detail::Touch touch = detail::touchItem(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const ImVec2 center((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
    const float radius = hexRadius(size);

    ImVec2 points[6];
    detail::hexPoints(center, radius, points);
    ImGui::GetWindowDrawList()->AddConvexPolyFilled(
        points, 6, active ? Theme::accent(Theme::enabledAlpha) : Theme::ink(touch.held ? Theme::touchedAlpha : Theme::groupAlpha));
    drawIcon(center, radius * 0.5f, icon, active ? Theme::onEnabled() : Theme::ink(Theme::textAlpha));
    return touch.tapped;
}

}  // namespace widgets
