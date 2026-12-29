#include "PanelSwitch.hpp"

#include "UI/Theme.hpp"
#include "Common.hpp"
#include "Text.hpp"

#include <algorithm>

/// @file PanelSwitch.cpp
/// @brief The panel switch drawn.

namespace widgets {

bool panelSwitch(const char* id, ImVec2 size, const char* label, const char* const* options,
                 int count, int* index)
{
    if (count < 1) return false;
    const int was = std::clamp(*index, 0, count - 1);

    // The hardware prints a two-position switch's choices above and below the lever, so
    // which way it is thrown reads without having to know the control. A selector with
    // more positions cannot do that, so it names where it is set underneath instead.
    const bool twoWay = count == 2;
    const float lineH = Theme::px(12.0f);
    const float capH = label != nullptr ? Theme::px(13.0f) : 0.0f;
    const float bodyH = std::max(Theme::px(26.0f), size.y - capH - lineH * 2.0f);
    const float bodyW = std::min(size.x * 0.60f, Theme::px(22.0f));
    const float font = Theme::baseFontSize * 0.60f;

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float cx = origin.x + size.x * 0.5f;
    const float y0 = origin.y;

    // upper caption: the choice throwing it up selects
    if (twoWay)
        textCentered(ImVec2(cx - size.x * 0.5f, y0), ImVec2(cx + size.x * 0.5f, y0 + lineH),
                     options[count - 1], font, Theme::ink(Theme::textAlpha));

    // The lever is drawn the size the panel draws it, but a finger needs more than
    // that: the whole column, captions included, is the touch target.
    ImGui::SetCursorScreenPos(ImVec2(cx - size.x * 0.5f, y0));
    ImGui::InvisibleButton(id, ImVec2(size.x, lineH * 2.0f + bodyH));
    const bool active = ImGui::IsItemActive();
    const ImVec2 min(cx - bodyW * 0.5f, y0 + lineH);
    const ImVec2 max(cx + bodyW * 0.5f, y0 + lineH + bodyH);

    // Throwing it is a matter of touching where you want it, not stepping round one
    // position at a time - with eight sources to choose from that was unusable. Up is
    // the last option, down the first, as on a lever.
    int at = was;
    if (active) {
        const float t = std::clamp((ImGui::GetIO().MousePos.y - min.y) / std::max(1.0f, bodyH),
                                   0.0f, 0.999f);
        at = count - 1 - static_cast<int>(t * static_cast<float>(count));
        at = std::clamp(at, 0, count - 1);
        *index = at;
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    // the switch body, dark like the lever housing it sits in
    draw->AddRectFilled(min, max,
                        Theme::ink(active ? Theme::touchedAlpha : Theme::enabledAlpha * 0.82f),
                        Theme::px(3.0f));

    // the positions it can be thrown to, so a selector shows how far it can travel
    if (count > 2)
        for (int i = 1; i < count; ++i) {
            const float ty = min.y + bodyH * static_cast<float>(i) / static_cast<float>(count);
            draw->AddLine(ImVec2(min.x + Theme::px(2.0f), ty), ImVec2(max.x - Theme::px(2.0f), ty),
                          Theme::onEnabled() & 0x30FFFFFFu, 1.0f);
        }

    // the lever, at the position it is thrown to
    const float slice = bodyH / static_cast<float>(count);
    const float nubH = std::max(Theme::px(6.0f), slice - Theme::px(3.0f));
    const float ny = min.y + bodyH - slice * static_cast<float>(at + 1) + (slice - nubH) * 0.5f;
    draw->AddRectFilled(ImVec2(min.x + Theme::px(2.0f), ny),
                        ImVec2(max.x - Theme::px(2.0f), ny + nubH),
                        Theme::onEnabled(), Theme::px(2.0f));

    // lower caption: the other choice, or where a selector is set
    const float belowY = max.y;
    textCentered(ImVec2(cx - size.x * 0.5f, belowY), ImVec2(cx + size.x * 0.5f, belowY + lineH),
                 twoWay ? options[0] : options[at], font,
                 twoWay ? Theme::ink(Theme::textAlpha) : Theme::accent(Theme::enabledAlpha));

    if (label != nullptr)
        textCentered(ImVec2(cx - size.x * 0.5f, belowY + lineH),
                     ImVec2(cx + size.x * 0.5f, belowY + lineH + capH), label,
                     Theme::baseFontSize * 0.58f, Theme::ink(Theme::labelAlpha));
    return at != was;
}

}  // namespace widgets
