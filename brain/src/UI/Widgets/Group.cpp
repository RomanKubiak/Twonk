#include "Group.hpp"

#include "UI/Theme.hpp"
#include "Common.hpp"
#include "Text.hpp"

#include <algorithm>

/// @file Group.cpp
/// @brief Boxes round a group of controls.

namespace widgets {

ImVec4 colourBox(ImVec2 pos, ImVec2 size, const char* name, ImU32 colour)
{
    const auto alpha = [colour](float a) {
        return (colour & ~IM_COL32_A_MASK) | (static_cast<ImU32>(std::clamp(a, 0.0f, 1.0f) * 255.0f) << IM_COL32_A_SHIFT);
    };
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float round = Theme::px(7.0f);
    const float stripH = Theme::px(19.0f);
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    d->AddRectFilled(pos, end, alpha(0.10f), round);
    d->AddRectFilled(pos, ImVec2(end.x, pos.y + stripH), alpha(0.85f), round, ImDrawFlags_RoundCornersTop);
    d->AddRect(pos, end, alpha(0.65f), round, Theme::px(1.5f));
    textLeft(ImVec2(pos.x + Theme::px(9.0f), pos.y), ImVec2(end.x - Theme::px(6.0f), pos.y + stripH), name, Theme::px(12.0f),
             IM_COL32(16, 16, 18, 255));
    const float pad = Theme::px(8.0f);
    return ImVec4(pos.x + pad, pos.y + stripH + Theme::px(4.0f), end.x - pad, end.y - Theme::px(6.0f));
}

ImVec4 groupBox(ImVec2 pos, ImVec2 size, const char* name)
{
    const float pad = Theme::px(10.0f);
    const float labelH = Theme::px(16.0f);
    const float labelSize = Theme::px(12.0f);
    const ImVec2 min = pos;
    const ImVec2 max(pos.x + size.x, pos.y + size.y);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRect(min, max, Theme::ink(Theme::outlineAlpha), Theme::px(8.0f), Theme::px(1.5f));

    // title in the top-left, with a short background gap so it reads as breaking the border line
    const float textW = textSize(name, labelSize).x;
    const ImVec2 labelPos(min.x + pad, min.y - labelSize * 0.5f);
    drawList->AddRectFilled(ImVec2(labelPos.x - Theme::px(3.0f), min.y - Theme::px(1.0f)),
                            ImVec2(labelPos.x + textW + Theme::px(3.0f), min.y + labelSize * 0.5f + Theme::px(1.0f)),
                            Theme::background());
    text(labelPos, name, labelSize, Theme::ink(Theme::labelAlpha));

    return ImVec4(min.x + pad, min.y + labelH, max.x - pad, max.y - pad);
}

}  // namespace widgets
