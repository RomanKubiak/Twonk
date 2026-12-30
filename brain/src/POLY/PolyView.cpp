#include "PolyView.hpp"

#include "CELLS/CellPanelView.hpp"
#include "CELLS/CellRack.hpp"
#include "CORE/Parameters.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>

/// @file PolyView.cpp
/// @brief The POLY page: its tabs, and the panel of the synth chosen.

PolyView::PolyView(Parameters& params, CellRack& rack) : params(params), rack(rack), hands(PolySeqView::device, [this](int index, const unsigned char* bytes, int count) { this->rack.polyMidi(index, bytes, count); })
{
    // for the headless screenshots: what is under the synth, the sequencer with something in it
    if (const char* wanted = std::getenv("TWONK_POLY_LOWER")) {
        const std::string w = wanted;
        lower = w == "none" ? none : w == "keys" ? keys : sequencer;
        full = w == "full";
        if (lower == sequencer) {
            PolySeq& seq = PolySeq::of(0);
            for (const int p : {48, 63, 67, 70}) seq.put(0, p, 6, 110);
            for (const int p : {56, 60, 63}) seq.put(8, p, 4, 80);
            seq.put(12, 72, 2, 100), seq.put(14, 70, 2, 90);
            for (const int p : {46, 62, 65}) seq.put(16, p, 16, 100);
            seq.length = 32;
        }
    }
}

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
    const float each = Theme::px(130.0f), between = Theme::px(4.0f);
    tabs.draw("poly", pos, size.x, names, at, now >= 0 ? name.c_str() : nullptr, now >= 0 ? 2.0f * (each + between) : 0.0f);
    if (now >= 0) {   // what is under it: the one lit touched again, nothing
        static constexpr const char* under[2] = {"KEYS", "SEQUENCER"};
        for (int k = 0; k < 2; ++k) {
            const Lower mine = k ? sequencer : keys;
            ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - static_cast<float>(2 - k) * (each + between), pos.y + Theme::px(3.0f)));
            ImGui::PushID(9300 + k);
            if (widgets::button("lower", under[k], ImVec2(each, widgets::DeviceTabs::height() - Theme::px(6.0f)), lower == mine)) lower = lower == mine ? none : mine, full = false;
            ImGui::PopID();
        }
    }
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
    if (tabs.adding || now < 0) hands.release();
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
    // the keys or the sequencer from the page's foot, the panel over it
    ImVec2 above = room;
    const float gap = Theme::px(6.0f), tall = lower == none ? 0.0f : lower == keys ? std::clamp(room.y * 0.25f, Theme::px(150.0f), Theme::px(230.0f)) : full ? room.y : room.y * 0.46f;
    if (tall > 0.0f) above.y -= tall + gap;
    if (panel.ui) panel.ui->keysUnder = lower != none;
    if (above.y > Theme::px(60.0f)) cellpanel::draw(panel, from, above);
    const ImVec2 foot(from.x, from.y + room.y - tall), footSize(room.x, tall);
    if (lower == keys) hands.drawKeys(now, foot, footSize);
    else if (lower == sequencer) hands.drawSequencer(now, foot, footSize, full);
    else hands.release();
    ImGui::PopID();
}
