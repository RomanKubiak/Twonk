#include "SequenceView.hpp"

#include "Schaltwerk.hpp"

#include "Theme.hpp"
#include "Widgets.hpp"

#include <cstdlib>

SequenceView::SequenceView(Arp1601View& a, Schaltwerk& s) : arp(a), sw(s)
{
    if (std::getenv("GROOVECAN_SEQ_SCHALTWERK")) which = schaltwerk;   // open on it (screenshots)
    if (const char* m = std::getenv("GROOVECAN_SCHALTWERK_MENU"))       // "4,4": press NOTE twice (screenshots)
        for (const char* c = m; *c;) {
            s.pressMenu(std::atoi(c));
            while (*c && *c != ',') ++c;
            if (*c == ',') ++c;
        }
}

void SequenceView::draw(ImVec2 pos, ImVec2 size)
{
    // which sequencer, along the top
    const float pad = Theme::px(4), rowH = Theme::px(26), w = Theme::px(130);
    static constexpr const char* names[3] = {"1601  1", "1601  2", "SCHALTWERK"};
    for (int k = 0; k < 3; ++k) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad + static_cast<float>(k) * (w + pad), pos.y + pad));
        ImGui::PushID(9100 + k);
        if (widgets::button("which", names[k], ImVec2(w, rowH), which == k)) which = static_cast<Which>(k);
        ImGui::PopID();
    }
    const float top = rowH + pad * 2.0f;
    const ImVec2 at(pos.x, pos.y + top), room(size.x, size.y - top);
    if (which == schaltwerk) sw.draw(at, room);
    else {
        arp.showOnly(which == arp1601 ? 0 : 1);
        arp.draw(at, room);
    }
}

void SequenceView::drawOne(Which w, ImVec2 pos, ImVec2 size)
{
    which = w;
    if (which == schaltwerk) sw.draw(pos, size);
    else {
        arp.showOnly(which == arp1601 ? 0 : 1);
        arp.draw(pos, size);
    }
}
