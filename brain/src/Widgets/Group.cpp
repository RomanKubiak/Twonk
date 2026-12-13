#include "Widgets/Group.hpp"

#include "Theme.hpp"
#include "Widgets/Common.hpp"
#include "Widgets/Text.hpp"

namespace widgets {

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
