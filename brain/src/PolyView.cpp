#include "PolyView.hpp"

#include "CellPanelView.hpp"
#include "CellRack.hpp"
#include "Parameters.hpp"
#include "Seq1601.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <string>

int PolyView::current() const
{
    if (synths::here(synths::poly, which)) return which;
    for (int i = 0; i < synths::each; ++i)
        if (synths::here(synths::poly, i)) return i;
    return -1;
}

View::LiveTarget PolyView::liveTarget() const
{
    const int now = current();
    if (now < 0) return {};
    LiveTarget t;
    t.kind = LiveTarget::instrument;
    t.target = Seq1601::synthTarget(synths::poly, now);
    return t;
}

void PolyView::draw(ImVec2 pos, ImVec2 size)
{
    std::vector<int> list;
    std::vector<widgets::DeviceTabs::Tab> names;
    int now = current(), at = -1;
    for (int i = 0; i < synths::each; ++i) {
        if (!synths::here(synths::poly, i)) continue;
        if (i == now) at = static_cast<int>(list.size());
        list.push_back(i);
        names.push_back({synths::name(synths::poly, i)});
    }
    const std::string name = now >= 0 ? synths::name(synths::poly, now) : "";
    tabs.draw("poly", pos, size.x, names, at, now >= 0 ? name.c_str() : nullptr);
    if (tabs.tapped >= 0) {
        now = which = list[static_cast<std::size_t>(tabs.tapped)];
        tabs.chosen();
    }
    if (tabs.removed && now >= 0) {
        synths::remove(params, synths::poly, now);
        now = which = std::max(0, current());
        tabs.chosen();
        return;
    }
    const float top = widgets::DeviceTabs::height(), pad = Theme::px(4.0f);
    const ImVec2 from(pos.x + pad, pos.y + top + pad), room(size.x - pad * 2.0f, size.y - top - pad * 2.0f);
    if (tabs.adding) {
        const std::vector<std::string> can = CellRack::polyNames();   // OFF, then the synths
        const bool space = static_cast<int>(list.size()) < synths::each;
        std::vector<widgets::DeviceTabs::Kind> kinds;
        for (std::size_t k = 1; k < can.size(); ++k) {
            const auto n = std::count_if(list.begin(), list.end(), [&](int i) {
                const Parameter* p = params.find(synths::owner(synths::poly, i) + ".synth");
                return p && p->intValue() == static_cast<int>(k);
            });
            kinds.push_back({can[k], (n > 0 ? std::to_string(n) + " here" : std::string("none here")) + (space ? "" : ", the page is full"), space});
        }
        const std::string title = "ADD A SYNTH  -  any of them, up to " + std::to_string(synths::each) + " in all";
        if (const int k = tabs.drawAdd(from, room, title.c_str(), kinds); k >= 0)
            if (const int i = synths::add(params, synths::poly, k + 1); i >= 0) {
                which = i;
                tabs.chosen();
            }
        return;
    }
    if (now < 0) {
        widgets::textCentered(from, ImVec2(from.x + room.x, from.y + room.y), "Nothing here: + ADD puts a synth on the page.", Theme::px(18.0f), Theme::ink(Theme::labelAlpha));
        return;
    }
    const std::string prefix = synths::owner(synths::poly, now);
    CellRack::Panel panel = rack.panel(prefix);
    ImGui::PushID(prefix.c_str());
    cellpanel::draw(panel, from, room);
    ImGui::PopID();
}
