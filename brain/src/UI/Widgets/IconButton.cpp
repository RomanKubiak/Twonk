#include "IconButton.hpp"

#include "UI/Theme.hpp"
#include "Common.hpp"

#include <algorithm>

/// @file IconButton.cpp
/// @brief The icons, and a button with one.

namespace widgets {

void drawIcon(ImVec2 center, float half, Icon icon, ImU32 color)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    switch (icon) {
    case Icon::play:
        drawList->AddTriangleFilled(ImVec2(center.x - half * 0.8f, center.y - half),
                                    ImVec2(center.x - half * 0.8f, center.y + half),
                                    ImVec2(center.x + half * 1.0f, center.y), color);
        break;
    case Icon::pause:
        drawList->AddRectFilled(ImVec2(center.x - half * 0.8f, center.y - half),
                                ImVec2(center.x - half * 0.25f, center.y + half), color);
        drawList->AddRectFilled(ImVec2(center.x + half * 0.25f, center.y - half),
                                ImVec2(center.x + half * 0.8f, center.y + half), color);
        break;
    case Icon::stop:
        drawList->AddRectFilled(ImVec2(center.x - half * 0.85f, center.y - half * 0.85f),
                                ImVec2(center.x + half * 0.85f, center.y + half * 0.85f), color);
        break;
    case Icon::open:  // a folder
        drawList->AddRectFilled(ImVec2(center.x - half, center.y - half * 0.8f),
                                ImVec2(center.x - half * 0.1f, center.y - half * 0.3f), color, half * 0.15f);
        drawList->AddRectFilled(ImVec2(center.x - half, center.y - half * 0.5f),
                                ImVec2(center.x + half, center.y + half * 0.8f), color, half * 0.15f);
        break;
    case Icon::save: {  // a floppy disk: outline with the cut corner, shutter and label
        const ImVec2 outline[5] = {
            ImVec2(center.x - half * 0.9f, center.y - half * 0.9f), ImVec2(center.x + half * 0.5f, center.y - half * 0.9f),
            ImVec2(center.x + half * 0.9f, center.y - half * 0.5f), ImVec2(center.x + half * 0.9f, center.y + half * 0.9f),
            ImVec2(center.x - half * 0.9f, center.y + half * 0.9f)};
        drawList->AddPolyline(outline, 5, color, half * 0.22f, ImDrawFlags_Closed);
        drawList->AddRectFilled(ImVec2(center.x - half * 0.45f, center.y - half * 0.85f),
                                ImVec2(center.x + half * 0.3f, center.y - half * 0.35f), color);
        drawList->AddRectFilled(ImVec2(center.x - half * 0.55f, center.y + half * 0.15f),
                                ImVec2(center.x + half * 0.55f, center.y + half * 0.85f), color);
        break;
    }
    }
}

bool iconButton(const char* id, Icon icon, ImVec2 size, bool enabled)
{
    const detail::Touch touch = detail::touchItem(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    float alpha = enabled ? Theme::enabledAlpha : Theme::idleAlpha;
    if (touch.held)
        alpha = enabled ? Theme::enabledAlpha * 0.75f : Theme::touchedAlpha;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(min, max, Theme::ink(alpha), Theme::px(detail::rounding));

    const ImU32 color = (enabled || touch.held) ? Theme::onEnabled() : Theme::ink(Theme::textAlpha);
    const ImVec2 center((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
    drawIcon(center, std::min(size.x, size.y) * 0.22f, icon, color);
    return touch.tapped;
}

}  // namespace widgets
