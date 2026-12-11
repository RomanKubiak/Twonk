#include "AcidView.hpp"

#include "Seq1601.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <cstdlib>

AcidView::AcidView(Tb303View& t, Engine& engine, Parameters& params)
    : tb303(t), proOne(engine, params, 0), mc202Panel(engine, params), waspPanel(engine, params), pifPanel(engine, params)
{
    if (std::getenv("GROOVECAN_ACID_PROONE")) which = proOnes;   // open on it (screenshots)
    if (std::getenv("GROOVECAN_ACID_MC202")) which = mc202;
    if (std::getenv("GROOVECAN_ACID_WASP")) which = wasp;
    if (std::getenv("GROOVECAN_ACID_PIF")) which = pif;
    if (std::getenv("GROOVECAN_ACID_LAIKA")) { which = pif; laika = true; }
    if (std::getenv("GROOVECAN_PIF_SEQ")) pifSeq[0] = pifSeq[1] = true;
    if (std::getenv("GROOVECAN_PROONE_SEQ")) proOneSeq = true;
    if (std::getenv("GROOVECAN_WASP_SEQ")) waspSeq = true;
}

void AcidView::draw(ImVec2 pos, ImVec2 size)
{
    // which instruments, along the top
    const float pad = Theme::px(4), rowH = Theme::px(26), w = std::min(Theme::px(130), (size.x - pad * 14.0f) / 9.0f);   // five, and up to four at the right
    static constexpr const char* names[5] = {"303  x4", "PRO-ONE", "MC-202", "WASP", "PIF"};
    for (int k = 0; k < 5; ++k) {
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
    // the Pro-One, the Wasp, the PIF and the Laika: their keyboard or their step sequencer under them - chosen at the
    // right of the top
    {
        bool& seq = which == wasp ? waspSeq : which == pif ? pifSeq[laika ? 1 : 0] : proOneSeq;
        static constexpr const char* lower[2] = {"KEYS", "SEQUENCER"};
        for (int k = 0; k < 2; ++k) {
            ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - pad - static_cast<float>(2 - k) * (w + pad), pos.y + pad));
            ImGui::PushID(9300 + k);
            if (widgets::button("lower", lower[k], ImVec2(w, rowH), seq == (k == 1))) seq = k == 1;
            ImGui::PopID();
        }
    }
    if (which == pif) {   // which of the two: left of those
        const bool russian = ImGui::GetFont()->IsGlyphInFont(0x041F);
        const char* models[2] = {russian ? "ПИФ" : "PIF", russian ? "ЛАЙКА" : "LAIKA"};
        for (int k = 0; k < 2; ++k) {
            ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - pad - static_cast<float>(4 - k) * (w + pad) - pad * 2.0f, pos.y + pad));
            ImGui::PushID(9400 + k);
            if (widgets::button("model", models[k], ImVec2(w, rowH), laika == (k == 1))) laika = k == 1;
            ImGui::PopID();
        }
        pifPanel.draw(at, room, laika, pifSeq[laika ? 1 : 0]);
        return;
    }
    if (which == wasp) {
        if (waspSeq) waspPanel.drawWithSequencer(at, room);
        else waspPanel.draw(at, room);
        return;
    }
    if (proOneSeq) proOne.drawWithSequencer(at, room);
    else proOne.drawWithKeys(at, room);
}

View::LiveTarget AcidView::liveTarget() const
{
    LiveTarget t;
    t.kind = LiveTarget::instrument;
    switch (which) {
    case tb303s: t.target = Seq1601::tb1 + tb303.liveVoice(); break;
    case proOnes: t.target = Seq1601::proOne1; break;
    case mc202: t.target = Seq1601::mc202; break;
    case wasp: t.target = Seq1601::wasp; break;
    case pif: t.target = laika ? Seq1601::laika : Seq1601::pif; break;
    }
    return t;
}
