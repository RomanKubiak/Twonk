#include "PolyView.hpp"

#include "CellPanelView.hpp"
#include "CellRack.hpp"
#include "Parameters.hpp"
#include "Seq1601.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>

namespace {
constexpr const char* prefix = "poly.1";
}

View::LiveTarget PolyView::liveTarget() const
{
    LiveTarget t;
    t.kind = LiveTarget::instrument;
    t.target = Seq1601::poly;
    return t;
}

void PolyView::draw(ImVec2 pos, ImVec2 size)
{
    Parameter* synth = params.find(std::string(prefix) + ".synth");
    if (!synth) return;
    // which synth, along the top, as the ACID page's instruments
    const float pad = Theme::px(4.0f), rowH = Theme::px(26.0f), w = Theme::px(130.0f);
    const std::vector<std::string>& names = synth->options();
    for (std::size_t k = 0; k < names.size(); ++k) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad + static_cast<float>(k) * (w + pad), pos.y + pad));
        ImGui::PushID(static_cast<int>(k));
        if (widgets::button("synth", names[k].c_str(), ImVec2(w, rowH), synth->intValue() == static_cast<int>(k))) synth->set(static_cast<float>(k));
        ImGui::PopID();
    }
    const float top = rowH + pad * 2.0f;
    const ImVec2 at(pos.x + pad, pos.y + top), room(size.x - pad * 2.0f, size.y - top - pad);
    if (synth->intValue() == 0) {
        widgets::textLeft(ImVec2(at.x + pad, at.y), ImVec2(at.x + room.x, at.y + Theme::px(60.0f)), "No synth runs. Pick one above to start it.",
                          Theme::px(16.0f), Theme::ink(Theme::labelAlpha));
        return;
    }
    CellRack::Panel panel = rack.panel(prefix);
    cellpanel::draw(panel, at, room);
}
