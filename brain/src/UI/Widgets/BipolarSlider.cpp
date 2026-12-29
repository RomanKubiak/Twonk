#include "BipolarSlider.hpp"
#include "Touch.hpp"

#include "UI/Theme.hpp"
#include "Common.hpp"

#include <algorithm>
#include <cmath>

/// @file BipolarSlider.cpp
/// @brief The slider with its zero in the middle.

namespace widgets {

bool bipolarSlider(const char* id, ImVec2 size, float* value)
{
    ImGui::InvisibleButton(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const touch::Finger* finger = touch::drag();   // a second finger, as well as the first
    const bool active = ImGui::IsItemActive() || finger;
    if (active) {
        const float x = finger ? finger->pos.x : ImGui::GetIO().MousePos.x;
        float v = std::clamp((x - min.x) / std::max(1.0f, size.x), 0.0f, 1.0f) * 2.0f - 1.0f;
        if (std::fabs(v) < 0.04f)
            v = 0.0f;  // centre detent
        *value = v;
    }
    const float v = std::clamp(*value, -1.0f, 1.0f);

    // the right side in the full accent, the inverted left side lighter
    const ImU32 fill = Theme::accent(v < 0.0f ? (active ? 0.5f : 0.35f) : (active ? Theme::enabledAlpha : Theme::enabledAlpha * 0.75f));
    detail::drawBar(min, max, false, 0.5f, 0.5f + v * 0.5f, fill, active);
    const float centerX = (min.x + max.x) * 0.5f;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(centerX, min.y + size.y * 0.2f), ImVec2(centerX, max.y - size.y * 0.2f),
                                        Theme::ink(Theme::outlineAlpha), Theme::px(1.5f));
    return active;
}

}  // namespace widgets
