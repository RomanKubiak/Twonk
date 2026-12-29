#include "Slider.hpp"
#include "Touch.hpp"

#include "UI/Theme.hpp"
#include "Common.hpp"

#include <algorithm>

/// @file Slider.cpp
/// @brief The plain slider.

namespace widgets {

bool slider(const char* id, ImVec2 size, float* value01)
{
    ImGui::InvisibleButton(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const touch::Finger* finger = touch::drag();   // a second finger, as well as the first
    const bool active = ImGui::IsItemActive() || finger;
    if (active) {
        const float x = finger ? finger->pos.x : ImGui::GetIO().MousePos.x;
        *value01 = std::clamp((x - min.x) / std::max(1.0f, size.x), 0.0f, 1.0f);
    }
    detail::drawBar(min, max, false, 0.0f, *value01, Theme::accent(active ? Theme::enabledAlpha : Theme::enabledAlpha * 0.75f), active);
    return active;
}

}  // namespace widgets
