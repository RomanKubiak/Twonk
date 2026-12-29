#include "HexOptions.hpp"

#include "UI/Theme.hpp"
#include "Common.hpp"
#include "Text.hpp"

#include <algorithm>

/// @file HexOptions.cpp
/// @brief The track's hexagon drawn.

namespace widgets {

bool hexOptions(const char* id, ImVec2 size, const HeaderLook& look)
{
    const detail::Touch touch = detail::touchItem(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const ImVec2 center((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
    const float radius = hexRadius(size);

    const ImU32 fill = look.open ? look.text : (touch.held ? Theme::mix(look.fill, look.text, 0.3f) : look.fill);
    const ImU32 text = look.open ? look.fill : look.text;
    ImVec2 points[6];
    detail::hexPoints(center, radius, points);
    ImGui::GetWindowDrawList()->AddConvexPolyFilled(points, 6, fill);

    // the title shrinks to stay inside the hexagon
    const float maxWidth = radius * 1.45f;
    float titleSize = Theme::px(17.0f);
    const float measured = textSize(look.title, titleSize).x;
    if (measured > maxWidth)
        titleSize *= maxWidth / measured;
    const float split = center.y + radius * 0.2f;
    textCentered(ImVec2(min.x, center.y - radius * 0.62f), ImVec2(max.x, split), look.title, titleSize, text);
    textCentered(ImVec2(min.x, split), ImVec2(max.x, center.y + radius * 0.62f), look.subtitle, Theme::px(11.0f), text);
    if (look.flagged)
        hexMarker(ImVec2(center.x, center.y + radius * 0.74f), radius * 0.14f, text);
    return touch.tapped;
}

}  // namespace widgets
