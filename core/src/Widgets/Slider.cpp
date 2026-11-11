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
    detail::drawBar(min, max, false, 0.0f, *value01, Theme::accent(active ? Theme::enabledAlpha : Theme::enabledAlpha * 0.75f), active);
    return active;
}

}  // namespace widgets
