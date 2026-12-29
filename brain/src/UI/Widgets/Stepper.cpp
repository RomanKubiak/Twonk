#include "Stepper.hpp"

#include "UI/Theme.hpp"
#include "Button.hpp"
#include "Common.hpp"
#include "Text.hpp"

/// @file Stepper.cpp
/// @brief The stepper (Stepper.hpp).

namespace widgets {

int stepper(const char* id, const char* value, ImVec2 size)
{
    ImGui::PushID(id);
    int delta = 0;
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float buttonWidth = size.y;

    if (button("minus", "-", ImVec2(buttonWidth, size.y)))
        delta = -1;
    ImGui::SameLine(0.0f, 0.0f);
    const ImVec2 middleMin = ImGui::GetCursorScreenPos();
    const ImVec2 middleSize(size.x - 2.0f * buttonWidth, size.y);
    ImGui::Dummy(middleSize);
    ImGui::SameLine(0.0f, 0.0f);
    if (button("plus", "+", ImVec2(buttonWidth, size.y)))
        delta = 1;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRect(start, ImVec2(start.x + size.x, start.y + size.y), Theme::ink(Theme::groupAlpha),
                      Theme::px(detail::rounding));
    textCentered(middleMin, ImVec2(middleMin.x + middleSize.x, middleMin.y + middleSize.y), value,
                 ImGui::GetFontSize(), Theme::ink(Theme::textAlpha));
    ImGui::PopID();
    return delta;
}

}  // namespace widgets
