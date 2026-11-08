#include "Widgets/Fader.hpp"

#include "Theme.hpp"
#include "Widgets/Common.hpp"

#include <algorithm>

namespace widgets {

bool fader(const char* id, ImVec2 size, float* value01)
{
    ImGui::InvisibleButton(id, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const bool active = ImGui::IsItemActive();
    const float capH = Theme::px(26.0f);
    const float travel = std::max(1.0f, size.y - capH);

    // the value when the finger went down
    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID startKey = ImGui::GetItemID();
    if (ImGui::IsItemActivated())
        storage->SetFloat(startKey, *value01);
    bool moved = false;
    if (active && !isTap()) {
        const float dy = ImGui::GetIO().MousePos.y - ImGui::GetIO().MouseClickedPos[ImGuiMouseButton_Left].y;
        *value01 = std::clamp(storage->GetFloat(startKey) - dy / travel, 0.0f, 1.0f);
        moved = true;
    }

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const float cx = (min.x + max.x) * 0.5f;
    const float slotHalf = Theme::px(2.5f);
    drawList->AddRectFilled(ImVec2(cx - slotHalf, min.y), ImVec2(cx + slotHalf, max.y), Theme::ink(Theme::groupAlpha), slotHalf);
    const float capY = max.y - capH * 0.5f - std::clamp(*value01, 0.0f, 1.0f) * travel;
    const ImVec2 capMin(min.x, capY - capH * 0.5f);
    const ImVec2 capMax(max.x, capY + capH * 0.5f);
    drawList->AddRectFilled(capMin, capMax, Theme::ink(active ? Theme::touchedAlpha : Theme::enabledAlpha), Theme::px(detail::rounding * 0.6f));
    drawList->AddLine(ImVec2(min.x + Theme::px(4.0f), capY), ImVec2(max.x - Theme::px(4.0f), capY), Theme::onEnabled(), Theme::px(2.0f));
    return moved;
}

}  // namespace widgets
