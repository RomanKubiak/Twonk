#include "Widgets/PanelSwitch.hpp"

#include "Theme.hpp"
#include "Widgets/Common.hpp"
#include "Widgets/Text.hpp"

#include <algorithm>

namespace widgets {

bool panelSwitch(const char* id, ImVec2 size, const char* label, const char* const* options,
                 int count, int* index)
{
    if (count < 1) return false;
    const int at = std::clamp(*index, 0, count - 1);

    // The hardware prints a two-position switch's choices above and below the lever, so
    // which way it is thrown reads without having to know the control. A selector with
    // more positions cannot do that, so it names where it is set underneath instead.
    const bool twoWay = count == 2;
    const float lineH = Theme::px(11.0f);
    const float capH = label != nullptr ? Theme::px(12.0f) : 0.0f;
    const float bodyH = std::max(Theme::px(20.0f), size.y - capH - lineH * 2.0f);
    const float bodyW = std::min(size.x * 0.52f, Theme::px(17.0f));
    const float font = Theme::baseFontSize * 0.54f;

    const float cx = ImGui::GetCursorScreenPos().x + size.x * 0.5f;
    const float y0 = ImGui::GetCursorScreenPos().y;

    // upper caption: the choice throwing it up selects
    if (twoWay)
        textCentered(ImVec2(cx - size.x * 0.5f, y0), ImVec2(cx + size.x * 0.5f, y0 + lineH),
                     options[1], font, Theme::ink(Theme::textAlpha));

    // The lever is drawn small, as it is on the panel, but a finger needs more than
    // that: the whole column, captions included, is the touch target.
    ImGui::SetCursorScreenPos(ImVec2(cx - size.x * 0.5f, y0));
    const detail::Touch touch = detail::touchItem(id, ImVec2(size.x, lineH * 2.0f + bodyH));
    const ImVec2 min(cx - bodyW * 0.5f, y0 + lineH);
    const ImVec2 max(cx + bodyW * 0.5f, y0 + lineH + bodyH);

    bool moved = false;
    if (touch.tapped) {
        *index = (at + 1) % count;
        moved = true;
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    // the switch body, dark like the lever housing it sits in
    draw->AddRectFilled(min, max,
                        Theme::ink(touch.held ? Theme::touchedAlpha : Theme::enabledAlpha * 0.82f),
                        Theme::px(2.0f));

    // the lever, towards the end of travel it is thrown to
    const float nubH = (max.y - min.y) * (twoWay ? 0.45f : 0.28f);
    const float span = (max.y - min.y) - nubH - Theme::px(2.0f);
    const float frac = count > 1 ? 1.0f - static_cast<float>(at) / static_cast<float>(count - 1) : 0.0f;
    const float ny = min.y + Theme::px(1.0f) + frac * span;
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
    return moved;
}

}  // namespace widgets
