#include "Widgets/PanelSlider.hpp"

#include "Theme.hpp"

#include <algorithm>

namespace widgets {

bool panelSlider(const char* id, ImVec2 size, float* value01, bool bipolar)
{
    ImGui::InvisibleButton(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const bool active = ImGui::IsItemActive();

    const float capH = std::max(Theme::px(9.0f), size.y * 0.07f);
    const float top = min.y + capH * 0.5f;
    const float bottom = max.y - capH * 0.5f;
    const float travel = std::max(1.0f, bottom - top);

    if (active) {
        const float y = ImGui::GetIO().MousePos.y;
        *value01 = std::clamp((bottom - y) / travel, 0.0f, 1.0f);
    }
    const float v = std::clamp(*value01, 0.0f, 1.0f);
    const float y = bottom - v * travel;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float cx = (min.x + max.x) * 0.5f;

    // the travel slot
    const float slotW = std::max(Theme::px(3.0f), size.x * 0.10f);
    draw->AddRectFilled(ImVec2(cx - slotW * 0.5f, top), ImVec2(cx + slotW * 0.5f, bottom),
                        Theme::ink(Theme::groupAlpha), slotW * 0.5f);

    // tick marks either side, as the panel is printed
    const int ticks = 5;
    const float tickW = size.x * 0.22f;
    for (int i = 0; i <= ticks; ++i) {
        const float ty = top + travel * static_cast<float>(i) / static_cast<float>(ticks);
        const ImU32 col = Theme::ink(i == 0 || i == ticks ? Theme::outlineAlpha : Theme::idleAlpha * 1.6f);
        draw->AddLine(ImVec2(cx - slotW * 0.5f - tickW, ty), ImVec2(cx - slotW * 0.5f - Theme::px(1.0f), ty), col, 1.0f);
        draw->AddLine(ImVec2(cx + slotW * 0.5f + Theme::px(1.0f), ty), ImVec2(cx + slotW * 0.5f + tickW, ty), col, 1.0f);
    }

    // how far the cap has travelled, from the bottom or from the centre
    const float fromY = bipolar ? (top + bottom) * 0.5f : bottom;
    if (std::abs(y - fromY) > 1.0f)
        draw->AddRectFilled(ImVec2(cx - slotW * 0.5f, std::min(y, fromY)),
                            ImVec2(cx + slotW * 0.5f, std::max(y, fromY)),
                            Theme::accent(Theme::enabledAlpha * 0.55f), slotW * 0.5f);

    // the cap
    const float capW = size.x * 0.76f;
    const ImVec2 a(cx - capW * 0.5f, y - capH * 0.5f);
    const ImVec2 b(cx + capW * 0.5f, y + capH * 0.5f);
    draw->AddRectFilled(a, b, Theme::accent(active ? Theme::enabledAlpha : Theme::enabledAlpha * 0.85f),
                        Theme::px(2.0f));
    draw->AddLine(ImVec2(a.x + Theme::px(1.0f), y), ImVec2(b.x - Theme::px(1.0f), y),
                  Theme::contrastOn(Theme::accent(Theme::enabledAlpha)), 1.0f);
    return active;
}

}  // namespace widgets
