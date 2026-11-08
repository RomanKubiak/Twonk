#include "Widgets/Slider.hpp"

#include "Theme.hpp"
#include "Widgets/Common.hpp"

#include <algorithm>

namespace widgets {

bool slider(const char* id, ImVec2 size, float* value01)
{
    ImGui::InvisibleButton(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const bool active = ImGui::IsItemActive();
    if (active) {
        const float x = ImGui::GetIO().MousePos.x;
        *value01 = std::clamp((x - min.x) / std::max(1.0f, size.x), 0.0f, 1.0f);
    }
    const float t = std::clamp(*value01, 0.0f, 1.0f);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const float r = Theme::px(detail::rounding);
    const float trackHeight = size.y * 0.42f;
    const ImVec2 trackMin(min.x, (min.y + max.y - trackHeight) * 0.5f);
    const ImVec2 trackMax(max.x, trackMin.y + trackHeight);
    drawList->AddRectFilled(trackMin, trackMax, Theme::ink(Theme::idleAlpha), r);
    const float fillX = min.x + size.x * t;
    drawList->AddRectFilled(trackMin, ImVec2(fillX, trackMax.y),
                            Theme::ink(active ? Theme::touchedAlpha : Theme::groupAlpha), r);
    // handle
    const float half = Theme::px(9.0f);
    const float handleX = std::clamp(fillX, min.x + half, max.x - half);
    drawList->AddRectFilled(ImVec2(handleX - half, min.y), ImVec2(handleX + half, max.y),
                            Theme::ink(Theme::enabledAlpha), r);
    return active;
}

}  // namespace widgets
