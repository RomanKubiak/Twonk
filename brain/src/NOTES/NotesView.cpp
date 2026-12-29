#include "NotesView.hpp"

#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <string>
#include <strings.h>

/// @file NotesView.cpp
/// @brief The NOTES page.

NoteSource* NotesView::current() const
{
    if (NoteSource* s = sources.find(kind, number)) return s;
    return sources.all().empty() ? nullptr : sources.all().front().get();
}

void NotesView::choose(const NoteSource& s)
{
    kind = s.kind;
    number = s.number;
    tabs.chosen();
}

View::LiveTarget NotesView::liveTarget() const
{
    const NoteSource* s = current();
    return s ? s->liveTarget() : LiveTarget{};
}

bool NotesView::selectInside(const char* wanted)
{
    const auto is = [wanted](const char* s) { return strcasecmp(s, wanted) == 0; };
    for (const auto& s : sources.all())
        if (is(s->name().c_str()) || is(NoteSource::kindName(s->kind)) || is(NoteSource::kindWord(s->kind))) {
            choose(*s);
            return true;
        }
    for (int k = 0; k < NoteSource::kindCount; ++k)
        if (is(NoteSource::kindName(k)) || is(NoteSource::kindWord(k)))
            if (const NoteSource* s = sources.add(k)) {
                choose(*s);
                return true;
            }
    return false;
}

const char* NotesView::shownName() const
{
    const NoteSource* s = current();
    shown = s ? s->name() : name();
    return shown.c_str();
}

void NotesView::draw(ImVec2 pos, ImVec2 size)
{
    const auto& all = sources.all();
    NoteSource* now = current();
    std::vector<widgets::DeviceTabs::Tab> names;
    int at = -1;
    for (std::size_t k = 0; k < all.size(); ++k) {
        const KeyTrigger* keys = all[k]->keys();   // started from the keyboard: a lamp, lit while it plays
        names.push_back({all[k]->name(), !keys || !keys->active() ? 0 : keys->playing() ? 2 : 1});
        if (all[k].get() == now) at = static_cast<int>(k);
    }
    const std::string name = now ? now->name() : std::string();
    tabs.draw("notes", pos, size.x, names, at, now ? name.c_str() : nullptr);
    if (tabs.tapped >= 0) {
        choose(*all[static_cast<std::size_t>(tabs.tapped)]);
        now = current();
    }
    if (tabs.removed && now) {
        const std::size_t k = static_cast<std::size_t>(at);
        sources.remove(now);
        if (!all.empty()) choose(*all[std::min(k, all.size() - 1)]);
        now = current();
    }
    const float top = widgets::DeviceTabs::height();
    const ImVec2 from(pos.x, pos.y + top), area(size.x, size.y - top);
    if (tabs.adding) {   // what can be added, each with what it is
        std::vector<widgets::DeviceTabs::Kind> kinds;
        std::vector<int> which;
        for (int k = 0; k < NoteSource::kindCount; ++k) {
            if (!sources.canAdd(k)) continue;
            std::string what = NoteSource::describe(k);
            if (const auto n = std::count_if(all.begin(), all.end(), [k](const auto& s) { return s->kind == k; }); n > 0) what += "  -  " + std::to_string(n) + " here";
            kinds.push_back({NoteSource::kindName(k), std::move(what)});
            which.push_back(k);
        }
        if (const int k = tabs.drawAdd(from, area, "ADD A SOURCE OF NOTES  -  as many of each as you like", kinds); k >= 0)
            if (const NoteSource* s = sources.add(which[static_cast<std::size_t>(k)])) choose(*s);
        return;
    }
    if (!now) {
        widgets::textCentered(from, ImVec2(from.x + area.x, from.y + area.y), "Nothing here: + ADD puts a source of notes on the page.", Theme::px(18.0f),
                              Theme::ink(Theme::labelAlpha));
        return;
    }
    ImGui::PushID(now->owner().c_str());
    now->draw(from, area);
    ImGui::PopID();
}
