#include "NotesView.hpp"

#include "Theme.hpp"
#include "Widgets.hpp"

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
    adding = removing = false;
    reveal = true;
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
    const float pad = Theme::px(6.0f), h = Theme::px(34.0f), addW = Theme::px(100.0f), removeW = Theme::px(210.0f);
    const ImU32 band = IM_COL32(190, 156, 112, 255);
    ImDrawList* d = ImGui::GetWindowDrawList();
    const auto& all = sources.all();
    NoteSource* now = current();
    // the tabs, then + ADD; at the right REMOVE for the one shown. More than fit: narrower, then dragged along
    const float room = size.x - removeW - addW - 4.0f * pad;
    const float count = static_cast<float>(std::max<std::size_t>(1, all.size()));
    const float w = std::clamp(room / count - pad, Theme::px(116.0f), Theme::px(140.0f));
    const float total = static_cast<float>(all.size()) * (w + pad), over = std::max(0.0f, total - room);
    const float left = pos.x + pad, top0 = pos.y + pad * 0.5f;
    if (reveal)
        for (std::size_t k = 0; k < all.size(); ++k)
            if (all[k].get() == now) {
                const float at = static_cast<float>(k) * (w + pad);
                if (at < scroll) scroll = at;
                if (at + w > scroll + room) scroll = at + w - room;
            }
    reveal = false;
    scroll = std::clamp(scroll, 0.0f, over);
    d->PushClipRect(ImVec2(left, pos.y), ImVec2(left + std::max(0.0f, room), top0 + h), true);
    const NoteSource* tapped = nullptr;
    for (std::size_t k = 0; k < all.size(); ++k) {
        const ImVec2 at(left + static_cast<float>(k) * (w + pad) - scroll, top0);
        const float seen0 = std::max(at.x, left), seen1 = std::min(at.x + w, left + room);
        if (seen1 - seen0 < Theme::px(8.0f)) continue;
        ImGui::SetCursorScreenPos(ImVec2(seen0, at.y));
        ImGui::PushID(static_cast<int>(8600 + k));
        if (ImGui::InvisibleButton("tab", ImVec2(seen1 - seen0, h)) && widgets::isTap()) tapped = all[k].get();
        const bool pressed = ImGui::IsItemActive();
        if (pressed && over > 0.0f) scroll -= ImGui::GetIO().MouseDelta.x;
        const bool on = all[k].get() == now && !adding;
        const ImU32 fill = on ? band : Theme::mix(Theme::background(), band, pressed ? 0.5f : 0.2f);
        d->AddRectFilled(at, ImVec2(at.x + w, at.y + h), fill, Theme::px(6.0f));
        const std::string name = all[k]->name();
        widgets::textCentered(at, ImVec2(at.x + w, at.y + h), name.c_str(), Theme::px(14.0f), on ? Theme::contrastOn(band) : Theme::ink(Theme::textAlpha));
        if (const KeyTrigger* keys = all[k]->keys(); keys && keys->active())   // started from the keyboard: a lamp, lit while it plays
            d->AddCircleFilled(ImVec2(at.x + w - Theme::px(8.0f), at.y + Theme::px(8.0f)), Theme::px(4.0f),
                               keys->playing() ? IM_COL32(40, 190, 100, 255) : Theme::ink(Theme::outlineAlpha));
        ImGui::PopID();
    }
    d->PopClipRect();
    if (tapped) {
        choose(*tapped);
        now = current();
    }
    ImGui::SetCursorScreenPos(ImVec2(left + std::min(total, room), top0));
    if (widgets::button("notesadd", "+ ADD", ImVec2(addW, h), adding)) {
        adding = !adding;
        removing = false;
    }
    if (!adding && now) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - pad - removeW, top0));
        const std::string label = removing ? "REMOVE " + now->name() + "?" : "REMOVE";
        if (widgets::button("notesremove", label.c_str(), ImVec2(removeW, h), removing)) {
            if (!removing) {
                removing = true;
            } else {
                std::size_t k = 0;
                while (k < all.size() && all[k].get() != now) ++k;
                sources.remove(now);
                removing = false;
                if (!all.empty()) choose(*all[std::min(k, all.size() - 1)]);
                now = current();
            }
        }
    }
    const float top = h + pad;
    d->AddLine(ImVec2(pos.x, pos.y + top - 1.0f), ImVec2(pos.x + size.x, pos.y + top - 1.0f), Theme::mix(Theme::background(), band, 0.6f), Theme::px(2.0f));
    const ImVec2 at(pos.x, pos.y + top), area(size.x, size.y - top);

    if (adding) {   // what can be added, each with what it is
        float y = at.y + Theme::px(20.0f);
        widgets::textLeft(ImVec2(at.x + Theme::px(20), y), ImVec2(at.x + area.x, y + Theme::px(24)), "ADD A SOURCE OF NOTES  -  as many of each as you like", Theme::px(16.0f),
                          Theme::ink(Theme::labelAlpha));
        y += Theme::px(40.0f);
        for (int k = 0; k < NoteSource::kindCount; ++k) {
            if (!sources.canAdd(k)) continue;
            ImGui::SetCursorScreenPos(ImVec2(at.x + Theme::px(20), y));
            ImGui::PushID(k);
            const bool add = widgets::button("kind", NoteSource::kindName(k), ImVec2(Theme::px(220.0f), Theme::px(48.0f)));
            ImGui::PopID();
            std::string what = NoteSource::describe(k);
            if (const auto n = std::count_if(all.begin(), all.end(), [k](const auto& s) { return s->kind == k; }); n > 0) what += "  -  " + std::to_string(n) + " here";
            widgets::textLeft(ImVec2(at.x + Theme::px(260), y), ImVec2(at.x + area.x, y + Theme::px(48)), what.c_str(), Theme::px(15.0f), Theme::ink(Theme::textAlpha));
            y += Theme::px(56.0f);
            if (!add) continue;
            if (const NoteSource* s = sources.add(k)) choose(*s);
            break;
        }
        return;
    }
    if (!now) {
        widgets::textCentered(at, ImVec2(at.x + area.x, at.y + area.y), "Nothing here: + ADD puts a source of notes on the page.", Theme::px(18.0f),
                              Theme::ink(Theme::labelAlpha));
        return;
    }
    ImGui::PushID(now->owner().c_str());
    now->draw(at, area);
    ImGui::PopID();
}
