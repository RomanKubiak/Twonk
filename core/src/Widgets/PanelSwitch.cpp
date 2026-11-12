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
    const float labelH = label != nullptr ? std::min(Theme::px(13.0f), size.y * 0.38f) : 0.0f;
    const ImVec2 bodySize(size.x, std::max(Theme::px(12.0f), size.y - labelH));

    const detail::Touch touch = detail::touchItem(id, bodySize);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();

    bool moved = false;
    if (touch.tapped) {
        *index = (*index + 1) % count;
        moved = true;
    }
    const int at = std::clamp(*index, 0, count - 1);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    // A two-position switch is an on/off and lights when it is on. One with more
    // positions is a selector: lighting an arbitrary position would only draw the
    // eye to it, so it just shows where it is set.
    const bool lit = count == 2 && at != 0;
    draw->AddRectFilled(min, max,
                        lit ? Theme::accent(touch.held ? Theme::enabledAlpha : Theme::enabledAlpha * 0.85f)
                            : Theme::ink(touch.held ? Theme::touchedAlpha : Theme::groupAlpha),
                        Theme::px(3.0f));

    // the lever: a nub towards the end of travel the switch is at
    const float nubH = (max.y - min.y) * 0.34f;
    const float span = (max.y - min.y) - nubH - Theme::px(3.0f);
    const float frac = count > 1 ? static_cast<float>(at) / static_cast<float>(count - 1) : 0.0f;
    const float ny = min.y + Theme::px(1.5f) + frac * span;
    draw->AddRectFilled(ImVec2(min.x + Theme::px(2.0f), ny),
                        ImVec2(min.x + Theme::px(5.0f), ny + nubH),
                        lit ? Theme::contrastOn(Theme::accent(Theme::enabledAlpha))
                            : Theme::ink(Theme::outlineAlpha),
                        Theme::px(1.0f));

    textCentered(ImVec2(min.x + Theme::px(5.0f), min.y), max, options[at],
                 Theme::baseFontSize * 0.56f,
                 lit ? Theme::onEnabled() : Theme::ink(Theme::textAlpha));

    // The caption says what the switch is for, so it is set in the text ink rather
    // than the label ink: at this size the dimmer one was not readable on the panel.
    if (label != nullptr)
        textCentered(ImVec2(min.x, max.y), ImVec2(max.x, max.y + labelH), label,
                     Theme::baseFontSize * 0.60f, Theme::ink(Theme::textAlpha));
    return moved;
}

}  // namespace widgets
