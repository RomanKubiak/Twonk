#include "Widgets/BipolarSlider.hpp"

#include "Theme.hpp"
#include "Widgets/Common.hpp"

#include <algorithm>
#include <cmath>

namespace widgets {

bool bipolarSlider(const char* id, ImVec2 size, float* value)
{
    ImGui::InvisibleButton(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const bool active = ImGui::IsItemActive();
    if (active) {
        const float x = ImGui::GetIO().MousePos.x;
        float v = std::clamp((x - min.x) / std::max(1.0f, size.x), 0.0f, 1.0f) * 2.0f - 1.0f;
        if (std::fabs(v) < 0.04f)
            v = 0.0f;  // centre detent
        *value = v;
    }
    const float v = std::clamp(*value, -1.0f, 1.0f);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const float r = Theme::px(detail::rounding);
    const float trackHeight = size.y * 0.42f;
    const ImVec2 trackMin(min.x, (min.y + max.y - trackHeight) * 0.5f);
    const ImVec2 trackMax(max.x, trackMin.y + trackHeight);
    drawList->AddRectFilled(trackMin, trackMax, Theme::ink(Theme::idleAlpha), r);

    const float centerX = (min.x + max.x) * 0.5f;
    const float valueX = centerX + v * size.x * 0.5f;
    drawList->AddRectFilled(ImVec2(std::min(centerX, valueX), trackMin.y), ImVec2(std::max(centerX, valueX), trackMax.y),
                            v < 0.0f ? Theme::accent(active ? 0.55f : 0.35f)
                                     : Theme::ink(active ? Theme::touchedAlpha : Theme::groupAlpha * 1.6f));
    drawList->AddLine(ImVec2(centerX, min.y + size.y * 0.15f), ImVec2(centerX, max.y - size.y * 0.15f),
                      Theme::ink(Theme::outlineAlpha), Theme::px(1.5f));

    const float half = Theme::px(9.0f);
    const float handleX = std::clamp(valueX, min.x + half, max.x - half);
    drawList->AddRectFilled(ImVec2(handleX - half, min.y), ImVec2(handleX + half, max.y),
                            Theme::ink(Theme::enabledAlpha), r);
    return active;
}

}  // namespace widgets
