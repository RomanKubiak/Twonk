#include "AcidView.hpp"

#include "AUDIO/Engine.hpp"
#include "NOTES/NoteRecorder.hpp"
#include "CORE/Parameters.hpp"
#include "NOTES/RecordStrip.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cstdlib>
#include <strings.h>

/// @file AcidView.cpp
/// @brief The ACID page: its tabs, adding and removing synths (AcidView.hpp).

namespace {
constexpr const char* what[synths::poly] = {
    "the Sequential Pro-One: one voice, its sequencer and arpeggiator",
    "the EDP Wasp of 1978: one voice",
    "a Soviet toy transistor organ: one note, three registers",
    "an ARP Odyssey's sections built from the PIF's Soviet parts",
    "a singing monk with a vowel pad, on acid: filter, choir, glitch and echo",
    "the EMS VCS3 of 1969: three oscillators and a board of pins that joins everything",
    "bytebeat: a line of arithmetic you write, heard as sound, then looped, bent and crushed",
    "an Arduino that plays: a .hex runs on a chip in software, and its pins are the sound",
};
}

AcidView::AcidView(Tb303View& t, Engine& engine, Parameters& params) : tb303(t), engine(engine), params(params), mc202Panel(engine, params)
{
    for (int i = 0; i < synths::each; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        proOnes[k] = std::make_unique<ProOnePanel>(engine, params, i);
        wasps[k] = std::make_unique<WaspPanel>(engine, params, i);
        pifs[k] = std::make_unique<PifPanel>(engine, params, i);
        lamas[k] = std::make_unique<LamaPanel>(engine, params, i);
        vcs3s[k] = std::make_unique<Vcs3Panel>(engine, params, i);
        manglers[k] = std::make_unique<ManglerPanel>(engine, params, i);
        avrs[k] = std::make_unique<AvrPanel>(engine, params, i);
    }
    // open on it (screenshots): the parameters are not there yet
    if (std::getenv("TWONK_ACID_PROONE")) wanted = "PRO-ONE";
    if (std::getenv("TWONK_ACID_MC202")) wanted = "MC-202";
    if (std::getenv("TWONK_ACID_WASP")) wanted = "WASP";
    if (std::getenv("TWONK_ACID_PIF")) wanted = "PIF";
    if (std::getenv("TWONK_ACID_LAIKA")) wanted = "LAIKA";
    if (std::getenv("TWONK_ACID_LAMA")) wanted = "ACID LAMA";
    if (std::getenv("TWONK_ACID_VCS3")) wanted = "VCS3";
    if (std::getenv("TWONK_ACID_MANGLER")) wanted = "MANGLER";
    if (std::getenv("TWONK_ACID_AVR")) wanted = "AVR";
    if (std::getenv("TWONK_AVR_SEQ")) sequencer[synths::avr].fill(true);
    if (std::getenv("TWONK_MANGLER_SEQ")) sequencer[synths::mangler].fill(true);
    if (std::getenv("TWONK_VCS3_SEQ")) sequencer[synths::vcs3].fill(true);
    if (std::getenv("TWONK_LAMA_SEQ")) sequencer[synths::lama].fill(true);
    if (std::getenv("TWONK_PIF_SEQ")) sequencer[synths::pif].fill(true), sequencer[synths::laika].fill(true);
    if (std::getenv("TWONK_PROONE_SEQ")) sequencer[synths::proOne].fill(true);
    if (std::getenv("TWONK_WASP_SEQ")) sequencer[synths::wasp].fill(true);
}

std::vector<AcidView::Which> AcidView::all() const
{
    std::vector<Which> out = {{tb303s, 0}};
    if (synths::now().mc202) out.push_back({mc202, 0});
    for (int k = 0; k < synths::poly; ++k)
        for (int i = 0; i < synths::each; ++i)
            if (synths::here(k, i)) out.push_back({k, i});
    return out;
}

AcidView::Which AcidView::current() const 
{
    const bool there = which.kind == mc202 ? synths::now().mc202 : which.kind < 0 || synths::here(which.kind, which.index);
    return there ? which : Which{};
}

template <class Cell> void AcidView::recordRow(const std::string& owner, Cell& cell, ImVec2 at, ImVec2& room)
{
    // under the step sequencer: its recording row
    using S = typename Cell::Synth;
    int second = -1;
    for (int d = 0; d < S::sqDestCount(); ++d)
        if (S::sqDestControl(d) == -3) second = d;
    rec::StepSeqTarget target([&](int c) { return params.find(owner + "." + S::spec(S::sqKnobs + c).key); }, [&] { return cell.sqStepShown(); }, 48, second);
    const float h = widgets::recordStripHeight(), pad = Theme::px(6.0f);
    room.y -= h + pad * 2.0f;
    widgets::recordStrip(owner, target, ImVec2(at.x + pad, at.y + room.y + pad), ImVec2(room.x - pad * 2.0f, h));
}

void AcidView::draw(ImVec2 pos, ImVec2 size)
{
    if (!wanted.empty()) selectInside(std::exchange(wanted, {}).c_str());
    const bool russian = ImGui::GetFont()->IsGlyphInFont(0x041F);
    const std::vector<Which> list = all();
    Which now = current();
    std::vector<widgets::DeviceTabs::Tab> names;
    int at = 0;
    for (std::size_t k = 0; k < list.size(); ++k) {
        const Which w = list[k];
        std::string name = w.kind == tb303s ? "303  x4" : w.kind == mc202 ? "MC-202" : synths::name(w.kind, w.index);
        if (russian && w.kind == synths::pif) name.replace(0, 3, "ПИФ");
        if (russian && w.kind == synths::laika) name.replace(0, 5, "ЛАЙКА");
        const int on = w.kind == mc202 ? engine.mc202().on.load(std::memory_order_relaxed) ? 2 : 1 : w.kind >= 0 ? engine.synth(w.kind, w.index).control(cell::ctlOn) >= 0.5f ? 2 : 1 : 0;   // its power
        names.push_back({std::move(name), on});
        if (w == now) at = static_cast<int>(k);
    }
    const float pad = Theme::px(4), w = Theme::px(130), rowH = Theme::px(34);
    const std::string name = now.kind == mc202 ? "MC-202" : now.kind >= 0 ? synths::name(now.kind, now.index) : "";
    tabs.draw("acid", pos, size.x, names, at, goes(now) ? name.c_str() : nullptr, now.kind >= 0 && !tabs.adding ? 2.0f * (w + pad) : 0.0f);
    if (tabs.tapped >= 0) {
        choose(list[static_cast<std::size_t>(tabs.tapped)]);
        now = current();
    }
    if (tabs.removed && goes(now)) {
        if (now.kind == mc202) {
            synths::removeMc202(params);
            engine.mc202().factory();
        } else synths::remove(params, now.kind, now.index);
        choose(list[static_cast<std::size_t>(at) + 1 < list.size() ? static_cast<std::size_t>(at) + 1 : static_cast<std::size_t>(at) - 1]);
        return;
    }
    const float top = widgets::DeviceTabs::height();
    const ImVec2 from(pos.x, pos.y + top), room(size.x, size.y - top);
    if (tabs.adding) {
        std::vector<widgets::DeviceTabs::Kind> kinds;
        for (int k = 0; k < synths::poly; ++k) {
            int n = 0;
            for (int i = 0; i < synths::each; ++i) n += synths::here(k, i) ? 1 : 0;
            const char* const kind[synths::poly] = {"PRO-ONE", "WASP", russian ? "ПИФ" : "PIF", russian ? "ЛАЙКА" : "LAIKA", "ACID LAMA", "VCS3", "MANGLER", "AVR"};
            kinds.push_back({kind[k], std::string(what[k]) + (n > 0 ? "  -  " + std::to_string(n) + " here" : "") + (n == synths::each ? ", as many as there can be" : ""), n < synths::each});
        }
        const bool one = synths::now().mc202;
        kinds.push_back({"MC-202", std::string("the Roland MC-202 of 1983: one voice and its MicroComposer") + (one ? "  -  1 here, as many as there can be" : ""), !one});
        const std::string title = "ADD A SYNTH  -  up to " + std::to_string(synths::each) + " of each, one MC-202";
        if (const int k = tabs.drawAdd(from, room, title.c_str(), kinds); k >= 0)
            if (k == synths::poly) {   // the last of the list
                synths::addMc202(params);
                choose({mc202, 0});
            } else if (const int i = synths::add(params, k); i >= 0) choose({k, i});
        return;
    }
    if (now.kind == tb303s) tb303.draw(from, room);
    else if (now.kind == mc202) mc202Panel.draw(from, room);
    else {
        // its keyboard or its step sequencer under it - chosen at the right of the top
        bool& seq = sequencer[static_cast<std::size_t>(now.kind)][static_cast<std::size_t>(now.index)];
        static constexpr const char* lower[2] = {"KEYS", "SEQUENCER"};
        for (int k = 0; k < 2; ++k) {
            ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - static_cast<float>(2 - k) * (w + pad), pos.y + Theme::px(3.0f)));
            ImGui::PushID(9300 + k);
            if (widgets::button("lower", lower[k], ImVec2(w, rowH), seq == (k == 1))) seq = k == 1;
            ImGui::PopID();
        }
        ImGui::PushID(name.c_str());
        drawSynth(now, from, room);
        ImGui::PopID();
    }
}

void AcidView::drawSynth(Which w, ImVec2 at, ImVec2 room)
{
    const std::size_t i = static_cast<std::size_t>(w.index);
    const bool seq = sequencer[static_cast<std::size_t>(w.kind)][i];
    const std::string owner = synths::owner(w.kind, w.index);
    switch (w.kind) {
    case synths::proOne:
        if (seq) recordRow(owner, engine.proOne(w.index), at, room);
        seq ? proOnes[i]->drawWithSequencer(at, room) : proOnes[i]->drawWithKeys(at, room);
        break;
    case synths::wasp:
        if (seq) recordRow(owner, engine.wasp(w.index), at, room);
        seq ? wasps[i]->drawWithSequencer(at, room) : wasps[i]->draw(at, room);
        break;
    case synths::lama:
        if (seq) recordRow(owner, engine.lama(w.index), at, room);
        lamas[i]->draw(at, room, seq);
        break;
    case synths::vcs3:
        if (seq) recordRow(owner, engine.vcs3(w.index), at, room);
        vcs3s[i]->draw(at, room, seq);
        break;
    case synths::mangler:
        if (seq) recordRow(owner, engine.mangler(w.index), at, room);
        manglers[i]->draw(at, room, seq);
        break;
    case synths::avr:
        if (seq) recordRow(owner, engine.avr(w.index), at, room);
        avrs[i]->draw(at, room, seq);
        break;
    default:
        if (seq) w.kind == synths::laika ? recordRow(owner, engine.laika(w.index), at, room) : recordRow(owner, engine.pif(w.index), at, room);
        pifs[i]->draw(at, room, w.kind == synths::laika, seq);
        break;
    }
}

bool AcidView::selectInside(const char* name)
{
    if (strcasecmp(name, "MC-202") == 0) {
        if (!synths::now().mc202) synths::addMc202(params);
        choose({mc202, 0});
        return true;
    }
    for (const Which& w : all())
        if (w.kind >= 0 && strcasecmp(name, synths::name(w.kind, w.index)) == 0) {
            choose(w);
            return true;
        }
    for (int k = 0; k < synths::poly; ++k)   // a kind: the first there is, else a new one
        if (strcasecmp(name, synths::name(k, 0)) == 0) {
            for (int i = 0; i < synths::each; ++i)
                if (synths::here(k, i)) {
                    choose({k, i});
                    return true;
                }
            if (const int i = synths::add(params, k); i >= 0) choose({k, i});
            return true;
        }
    return false;
}

View::LiveTarget AcidView::liveTarget() const
{
    LiveTarget t;
    t.kind = LiveTarget::instrument;
    const Which w = current();
    t.target = w.kind == tb303s ? Seq1601::tb1 + tb303.liveVoice() : w.kind == mc202 ? static_cast<int>(Seq1601::mc202) : Seq1601::synthTarget(w.kind, w.index);
    return t;
}
