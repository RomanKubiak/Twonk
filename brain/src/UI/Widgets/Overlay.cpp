#include "Overlay.hpp"

#include "UI/Theme.hpp"
#include "Button.hpp"
#include "Common.hpp"
#include "Text.hpp"

/// @file Overlay.cpp
/// @brief The panel over a page.

namespace widgets {

/// @note Moved here from VideoView: the synth's preset picker wants the same panel.
ImVec4 beginOverlay(const char* id, ImVec2 pos, ImVec2 size, const char* title, bool& open)
{
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild(id, size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 farCorner(pos.x + size.x, pos.y + size.y);
    drawList->AddRectFilled(pos, farCorner, Theme::background());
    drawList->AddRectFilled(pos, farCorner, Theme::ink(Theme::idleAlpha));

    const float pad = Theme::px(14.0f);
    const ImVec2 panelMin(pos.x + pad, pos.y + pad);
    const ImVec2 panelMax(pos.x + size.x - pad, pos.y + size.y - pad);
    ImGui::SetCursorScreenPos(pos);
    ImGui::SetNextItemAllowOverlap();  // without this it takes the touches of everything on top of it
    if (ImGui::InvisibleButton("backdrop", size) && isTap()) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        if (m.x < panelMin.x || m.x > panelMax.x || m.y < panelMin.y || m.y > panelMax.y)
            open = false;
    }
    drawList->AddRectFilled(panelMin, panelMax, Theme::background(), Theme::px(9.0f));
    drawList->AddRect(panelMin, panelMax, Theme::ink(Theme::outlineAlpha), Theme::px(9.0f), Theme::px(2.0f));

    const float headH = Theme::px(44.0f);
    textLeft(ImVec2(panelMin.x + pad, panelMin.y), ImVec2(panelMax.x, panelMin.y + headH), title,
                      Theme::px(17.0f), Theme::ink(Theme::textAlpha));
    const float closeW = Theme::px(80.0f);
    ImGui::SetCursorScreenPos(ImVec2(panelMax.x - pad - closeW, panelMin.y + Theme::px(6.0f)));
    if (button("close", "CLOSE", ImVec2(closeW, Theme::px(32.0f))))
        open = false;
    return ImVec4(panelMin.x + pad, panelMin.y + headH, panelMax.x - pad, panelMax.y - pad);
}

}  // namespace widgets
