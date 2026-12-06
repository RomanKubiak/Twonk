#include "AcidView.hpp"

#include "Theme.hpp"
#include "Widgets.hpp"

#include <cstdlib>

AcidView::AcidView(Tb303View& t, Engine& engine, Parameters& params)
    : tb303(t), proOne1(engine, params, 0), proOne2(engine, params, 1), mc202Panel(engine, params), waspPanel(engine, params)
{
    if (std::getenv("GROOVECAN_ACID_PROONE")) which = proOnes;   // open on it (screenshots)
    if (std::getenv("GROOVECAN_ACID_MC202")) which = mc202;
    if (std::getenv("GROOVECAN_ACID_WASP")) which = wasp;
}

void AcidView::draw(ImVec2 pos, ImVec2 size)
{
    // which instruments, along the top
    const float pad = Theme::px(4), rowH = Theme::px(26), w = Theme::px(130);
    static constexpr const char* names[4] = {"303  x4", "PRO-ONE  x2", "MC-202", "WASP"};
    for (int k = 0; k < 4; ++k) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad + static_cast<float>(k) * (w + pad), pos.y + pad));
        ImGui::PushID(9200 + k);
        if (widgets::button("which", names[k], ImVec2(w, rowH), which == k)) which = static_cast<Which>(k);
        ImGui::PopID();
    }
    const float top = rowH + pad * 2.0f;
    const ImVec2 at(pos.x, pos.y + top), room(size.x, size.y - top);
    if (which == tb303s) {
        tb303.draw(at, room);
        return;
    }
    if (which == mc202) {
        mc202Panel.draw(at, room);
        return;
    }
    if (which == wasp) {
        waspPanel.draw(at, room);
        return;
    }
    // the two Pro-Ones, one above the other
    const float gap = Theme::px(6), h = (room.y - gap) * 0.5f;
    proOne1.draw(at, ImVec2(room.x, h));
    proOne2.draw(ImVec2(at.x, at.y + h + gap), ImVec2(room.x, h));
}
