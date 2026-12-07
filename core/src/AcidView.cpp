#include "AcidView.hpp"

#include "Seq1601.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <cstdlib>

AcidView::AcidView(Tb303View& t, Engine& engine, Parameters& params)
    : tb303(t), proOne(engine, params, 0), mc202Panel(engine, params), waspPanel(engine, params)
{
    if (std::getenv("GROOVECAN_ACID_PROONE")) which = proOnes;   // open on it (screenshots)
    if (std::getenv("GROOVECAN_ACID_MC202")) which = mc202;
    if (std::getenv("GROOVECAN_ACID_WASP")) which = wasp;
    if (std::getenv("GROOVECAN_PROONE_SEQ")) proOneSeq = true;
    if (std::getenv("GROOVECAN_WASP_SEQ")) waspSeq = true;
}

void AcidView::draw(ImVec2 pos, ImVec2 size)
{
    // which instruments, along the top
    const float pad = Theme::px(4), rowH = Theme::px(26), w = Theme::px(130);
    static constexpr const char* names[4] = {"303  x4", "PRO-ONE", "MC-202", "WASP"};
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
    // the Pro-One and the Wasp: their keyboard or their step sequencer under them - chosen at the
    // right of the top
    if (which == wasp || which == proOnes) {
        bool& seq = which == wasp ? waspSeq : proOneSeq;
        static constexpr const char* lower[2] = {"KEYS", "SEQUENCER"};
        for (int k = 0; k < 2; ++k) {
            ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - pad - static_cast<float>(2 - k) * (w + pad), pos.y + pad));
            ImGui::PushID(9300 + k);
            if (widgets::button("lower", lower[k], ImVec2(w, rowH), seq == (k == 1))) seq = k == 1;
            ImGui::PopID();
        }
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
    }
    return t;
}
