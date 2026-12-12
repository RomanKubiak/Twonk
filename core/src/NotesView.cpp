#include "NotesView.hpp"

#include "Parameters.hpp"
#include "SequenceView.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <strings.h>

/// @file NotesView.cpp
/// @brief The NOTES page.

namespace {
constexpr int defaults[] = {NotesView::roll, NotesView::arp1, NotesView::arp2, NotesView::schaltwerk, NotesView::hive};
const int allKinds[] = {NotesView::roll, NotesView::arp1, NotesView::arp2, NotesView::schaltwerk, NotesView::hive,
                        NotesView::darkTime, NotesView::darkTime + 1, NotesView::darkTime + 2, NotesView::darkTime + 3};

const char* describe(int kind)
{
    switch (kind) {
    case NotesView::roll: return "the piano roll of the odyssey voices";
    case NotesView::arp1: case NotesView::arp2: return "ARP 1601: two rows of eight, three gate buses";
    case NotesView::schaltwerk: return "Doepfer Schaltwerk: eight trigger tracks, patterns, songs";
    case NotesView::hive: return "rhythm generators on octagons";
    default: return "Doepfer Dark Time: two rows of eight, SKIP, STOP and JUMP";
    }
}
}  // namespace

NotesView::NotesView(Parameters& params, View& roll, SequenceView& sequences, View& hive, std::array<DarkTime, DarkTime::units>& darkTimes)
    : params(params), rollPage(roll), sequences(sequences), hivePage(hive), darkTimes(darkTimes), darkTimeView(params)
{
}

void NotesView::registerParameters(Parameters& params)
{
    Parameter& edited = params.add("notes.edited", "Tabs edited", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, -1);
    edited.setGroup("NOTES");
    for (int k = 0; k < maxTabs; ++k) {
        Parameter& t = params.add("notes.tab." + std::to_string(k + 1), "Tab", ParamKind::integer, 0, 99, 1, 0, ParamRole::none, k);
        t.setGroup("NOTES");
    }
}

const char* NotesView::kindName(int kind)
{
    switch (kind) {
    case roll: return "ROLL";
    case arp1: return "1601  1";
    case arp2: return "1601  2";
    case schaltwerk: return "SCHALTWERK";
    case hive: return "HIVE";
    case darkTime: return "DARK TIME 1";
    case darkTime + 1: return "DARK TIME 2";
    case darkTime + 2: return "DARK TIME 3";
    case darkTime + 3: return "DARK TIME 4";
    default: return "";
    }
}

void NotesView::refresh()
{
    const int wasKind = current < tabs.size() ? tabs[current] : none;
    tabs.clear();
    const Parameter* edited = params.find("notes.edited");
    if (!edited || !edited->boolValue()) {
        tabs.assign(std::begin(defaults), std::end(defaults));
    } else {
        for (int k = 0; k < maxTabs; ++k)
            if (const Parameter* t = params.find("notes.tab." + std::to_string(k + 1)); t && *kindName(t->intValue()) &&
                std::find(tabs.begin(), tabs.end(), t->intValue()) == tabs.end())
                tabs.push_back(t->intValue());
    }
    // the same source stays chosen when the tabs change round it (a session loaded)
    const auto again = std::find(tabs.begin(), tabs.end(), wasKind);
    if (again != tabs.end()) current = static_cast<std::size_t>(again - tabs.begin());
    if (current >= tabs.size()) current = tabs.empty() ? 0 : tabs.size() - 1;
}

bool NotesView::has(int kind) const { return std::find(tabs.begin(), tabs.end(), kind) != tabs.end(); }

void NotesView::writeTabs()
{
    if (Parameter* e = params.find("notes.edited")) e->set(1.0f);
    for (int k = 0; k < maxTabs; ++k)
        if (Parameter* t = params.find("notes.tab." + std::to_string(k + 1)))
            t->set(static_cast<float>(k < static_cast<int>(tabs.size()) ? tabs[static_cast<std::size_t>(k)] : none));
}

void NotesView::add(int kind)
{
    if (has(kind) || static_cast<int>(tabs.size()) >= maxTabs) return;
    tabs.push_back(kind);
    current = tabs.size() - 1;
    writeTabs();
}

void NotesView::remove(std::size_t tab)
{
    if (tab >= tabs.size()) return;
    tabs.erase(tabs.begin() + static_cast<std::ptrdiff_t>(tab));
    if (current >= tabs.size() && current > 0) --current;
    writeTabs();
}

View* NotesView::viewOf(int kind) const
{
    switch (kind) {
    case roll: return &rollPage;
    case hive: return &hivePage;
    default: return nullptr;
    }
}

View::LiveTarget NotesView::liveTarget() const
{
    if (current >= tabs.size()) return {};
    const int kind = tabs[current];
    if (View* v = viewOf(kind)) return v->liveTarget();
    if (kind >= darkTime) {   // what its first row plays
        LiveTarget t;
        const int target = darkTimes[static_cast<std::size_t>(kind - darkTime)].target(0);
        if (target != Seq1601::off) {
            t.kind = LiveTarget::instrument;
            t.target = target;
        }
        return t;
    }
    return sequences.liveTarget();
}

bool NotesView::selectInside(const char* name)
{
    for (std::size_t k = 0; k < tabs.size(); ++k) {
        const View* v = viewOf(tabs[k]);
        const bool match = strcasecmp(kindName(tabs[k]), name) == 0 || (v && (strcasecmp(v->name(), name) == 0 || (v->alias() && strcasecmp(v->alias(), name) == 0))) ||
                           ((tabs[k] == arp1 || tabs[k] == arp2 || tabs[k] == schaltwerk) && (strcasecmp(name, "SEQUENCE") == 0 || strcasecmp(name, "seq") == 0) &&
                            (tabs[k] != schaltwerk || std::getenv("GROOVECAN_SEQ_SCHALTWERK")));
        if (match) {
            current = k;
            return true;
        }
    }
    return false;
}

const char* NotesView::shownName() const { return current < tabs.size() ? kindName(tabs[current]) : name(); }

void NotesView::draw(ImVec2 pos, ImVec2 size)
{
    const float pad = Theme::px(6.0f), h = Theme::px(34.0f), w = Theme::px(140.0f);
    const ImU32 band = IM_COL32(190, 156, 112, 255);
    ImDrawList* d = ImGui::GetWindowDrawList();
    // the tabs, then + ADD; at the right REMOVE for the one shown
    float x = pos.x + pad;
    for (std::size_t k = 0; k < tabs.size(); ++k) {
        const ImVec2 at(x, pos.y + pad * 0.5f);
        ImGui::SetCursorScreenPos(at);
        ImGui::PushID(static_cast<int>(8600 + k));
        if (ImGui::InvisibleButton("tab", ImVec2(w, h)) && widgets::isTap()) {
            current = k;
            adding = false;
            removing = -1;
        }
        const bool on = k == current && !adding, pressed = ImGui::IsItemActive();
        const ImU32 fill = on ? band : Theme::mix(Theme::background(), band, pressed ? 0.5f : 0.2f);
        d->AddRectFilled(at, ImVec2(at.x + w, at.y + h), fill, Theme::px(6.0f));
        widgets::textCentered(at, ImVec2(at.x + w, at.y + h), kindName(tabs[k]), Theme::px(14.0f), on ? Theme::contrastOn(band) : Theme::ink(Theme::textAlpha));
        ImGui::PopID();
        x += w + pad;
    }
    const bool full = std::all_of(std::begin(allKinds), std::end(allKinds), [&](int kd) { return has(kd); });
    ImGui::SetCursorScreenPos(ImVec2(x, pos.y + pad * 0.5f));
    if (widgets::button("notesadd", "+ ADD", ImVec2(Theme::px(100.0f), h), adding, full)) {
        adding = !adding;
        removing = -1;
    }
    if (!adding && current < tabs.size()) {
        const float rw = Theme::px(200.0f);
        ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - pad - rw, pos.y + pad * 0.5f));
        const std::string label = removing == static_cast<int>(current) ? std::string("REMOVE ") + kindName(tabs[current]) + "?" : "REMOVE";
        if (widgets::button("notesremove", label.c_str(), ImVec2(rw, h), removing == static_cast<int>(current))) {
            if (removing == static_cast<int>(current)) {
                remove(current);
                removing = -1;
            } else {
                removing = static_cast<int>(current);
            }
        }
    }
    const float top = h + pad;
    d->AddLine(ImVec2(pos.x, pos.y + top - 1.0f), ImVec2(pos.x + size.x, pos.y + top - 1.0f), Theme::mix(Theme::background(), band, 0.6f), Theme::px(2.0f));
    const ImVec2 at(pos.x, pos.y + top), room(size.x, size.y - top);

    if (adding) {   // what can be added: those not on the page, each with what it is
        float y = at.y + Theme::px(20.0f);
        widgets::textLeft(ImVec2(at.x + Theme::px(20), y), ImVec2(at.x + room.x, y + Theme::px(24)), "ADD A SOURCE OF NOTES  -  its settings are as it was left",
                          Theme::px(16.0f), Theme::ink(Theme::labelAlpha));
        y += Theme::px(40.0f);
        for (int kind : allKinds) {
            if (has(kind)) continue;
            ImGui::SetCursorScreenPos(ImVec2(at.x + Theme::px(20), y));
            ImGui::PushID(kind);
            if (widgets::button("kind", kindName(kind), ImVec2(Theme::px(220.0f), Theme::px(48.0f)))) {
                add(kind);
                adding = false;
            }
            ImGui::PopID();
            widgets::textLeft(ImVec2(at.x + Theme::px(260), y), ImVec2(at.x + room.x, y + Theme::px(48)), describe(kind), Theme::px(15.0f),
                              Theme::ink(Theme::textAlpha));
            y += Theme::px(56.0f);
        }
        return;
    }
    if (current >= tabs.size()) {
        widgets::textCentered(at, ImVec2(at.x + room.x, at.y + room.y), "Nothing here: + ADD puts a source of notes on the page.", Theme::px(18.0f),
                              Theme::ink(Theme::labelAlpha));
        return;
    }
    const int kind = tabs[current];
    ImGui::PushID(8500 + kind);
    if (View* v = viewOf(kind)) v->draw(at, room);
    else if (kind >= darkTime) {
        const int unit = kind - darkTime;
        darkTimeView.draw(darkTimes[static_cast<std::size_t>(unit)], unit, at, room);
    } else {
        sequences.drawOne(kind == arp1 ? SequenceView::arp1601 : kind == arp2 ? SequenceView::arp1601b : SequenceView::schaltwerk, at, room);
    }
    ImGui::PopID();
}
