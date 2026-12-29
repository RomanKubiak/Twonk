#include "Rack99View.hpp"

#include "CELLS/CellPanelView.hpp"
#include "CELLS/CellRack.hpp"
#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

/// @file Rack99View.cpp
/// @brief The 99€ page: see Rack99View.hpp.

void Rack99View::draw(ImVec2 pos, ImVec2 size)
{
    Parameter* here = params.find(std::string(e99::prefix) + ".here");
    if (!here) return;
    if (!here->boolValue()) {
        const ImVec2 button(Theme::px(360.0f), Theme::px(90.0f)), middle(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f);
        widgets::textCentered(ImVec2(pos.x, middle.y - Theme::px(150.0f)), ImVec2(pos.x + size.x, middle.y - Theme::px(70.0f)),
                              "A modular rack: modules, and cables for audio, CV, gates and clock.", Theme::px(18.0f), Theme::ink(Theme::labelAlpha));
        ImGui::SetCursorScreenPos(ImVec2(middle.x - button.x * 0.5f, middle.y - button.y * 0.5f));
        if (widgets::button("power", "SWITCH THE RACK ON", button)) here->set(1.0f);
        return;
    }
    CellRack::Panel panel = rack.panel(e99::prefix);
    ImGui::PushID("e99");
    cellpanel::draw(panel, pos, size);
    ImGui::PopID();
}
