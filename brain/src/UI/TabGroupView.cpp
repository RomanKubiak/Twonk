#include "TabGroupView.hpp"

#include "MIXER/MixerView.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <strings.h>
#include <utility>

/// @file TabGroupView.cpp
/// @brief Pages under one tab, and the TASCAM page.

TabGroupView::TabGroupView(const char* name, const char* alias, TabColours colours, std::vector<View*> pages, std::vector<std::string> labels)
    : groupName(name), groupAlias(alias), colours(colours), pages(std::move(pages)), labels(std::move(labels))
{
    for (std::size_t k = this->labels.size(); k < this->pages.size(); ++k) this->labels.emplace_back(this->pages[k]->name());
}

float TabGroupView::barHeight() { return Theme::px(40.0f); }

void TabGroupView::draw(ImVec2 pos, ImVec2 size)
{
    const float pad = Theme::px(6.0f), h = barHeight() - pad, w = Theme::px(150.0f);
    // the tabs, in the group's colour when chosen
    const ImU32 band = colours.count > 0 ? colours.bands[0] : Theme::accent(1.0f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (std::size_t k = 0; k < pages.size(); ++k) {
        const ImVec2 at(pos.x + pad + static_cast<float>(k) * (w + pad), pos.y + pad * 0.5f);
        ImGui::SetCursorScreenPos(at);
        ImGui::PushID(static_cast<int>(8800 + k));
        if (ImGui::InvisibleButton("page", ImVec2(w, h)) && widgets::isTap()) {
            if (k == current) pages[k]->home();   // its tab again: the page from its start
            current = k;
        }
        const bool on = k == current, pressed = ImGui::IsItemActive();
        const ImU32 fill = on ? band : Theme::mix(Theme::background(), band, pressed ? 0.5f : 0.18f);
        d->AddRectFilled(at, ImVec2(at.x + w, at.y + h), fill, Theme::px(6.0f));
        widgets::textCentered(at, ImVec2(at.x + w, at.y + h), labels[k].c_str(), Theme::px(15.0f),
                              on ? Theme::contrastOn(band) : Theme::ink(Theme::textAlpha));
        ImGui::PopID();
    }
    const float y = pos.y + barHeight();
    d->AddLine(ImVec2(pos.x, y - 1.0f), ImVec2(pos.x + size.x, y - 1.0f), Theme::mix(Theme::background(), band, 0.6f), Theme::px(2.0f));
    ImGui::PushID(static_cast<int>(8700 + current));
    pages[current]->draw(ImVec2(pos.x, y), ImVec2(size.x, size.y - barHeight()));
    ImGui::PopID();
}

bool TabGroupView::selectInside(const char* name)
{
    for (std::size_t k = 0; k < pages.size(); ++k) {
        const char* alias = pages[k]->alias();
        if (strcasecmp(pages[k]->name(), name) == 0 || strcasecmp(labels[k].c_str(), name) == 0 || (alias && strcasecmp(alias, name) == 0) ||
            pages[k]->selectInside(name)) {
            current = k;
            return true;
        }
    }
    return false;
}

void TabGroupView::home()
{
    current = 0;
    pages[0]->home();
}

void TascamView::draw(ImVec2 pos, ImVec2 size) { mixer.drawMonitorMixer(pos, size); }
