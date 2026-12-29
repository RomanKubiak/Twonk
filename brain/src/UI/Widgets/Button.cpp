#include "Button.hpp"

#include "UI/Theme.hpp"
#include "Common.hpp"
#include "Text.hpp"

/// @file Button.cpp
/// @brief The plain button.

namespace widgets {

bool button(const char* id, const char* label, ImVec2 size, bool enabled, bool disabled)
{
    if (disabled)
        ImGui::BeginDisabled();
    const detail::Touch touch = detail::touchItem(id, size);
    if (disabled)
        ImGui::EndDisabled();

    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    float alpha = enabled ? Theme::enabledAlpha : Theme::idleAlpha;
    if (touch.held)
        alpha = enabled ? Theme::enabledAlpha * 0.75f : Theme::touchedAlpha;
    if (disabled)
        alpha = Theme::idleAlpha * 0.5f;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(min, max, Theme::ink(alpha), Theme::px(detail::rounding));
    const ImU32 textColor = disabled ? Theme::ink(Theme::labelAlpha * 0.5f)
                          : (enabled || touch.held) ? Theme::onEnabled()
                                                    : Theme::ink(Theme::textAlpha);
    textCentered(min, max, label, ImGui::GetFontSize(), textColor);
    return touch.tapped && !disabled;
}

}  // namespace widgets
