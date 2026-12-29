#include "MenuBar.hpp"

#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <strings.h>
#include <utility>

/// @file MenuBar.cpp
/// @brief The menu bar drawn, its taps.

MenuBar::MenuBar(std::vector<View*> views)
    : viewList(std::move(views))
{
}

float MenuBar::height()
{
    return Theme::px(48.0f);
}

void MenuBar::draw(ImVec2 pos, float width)
{
    ImGui::GetWindowDrawList()->AddLine(pos, ImVec2(pos.x + width, pos.y), Theme::ink(Theme::idleAlpha), 1.0f);

    const float pad = Theme::px(8.0f);
    const float gap = Theme::px(6.0f);
    const float count = static_cast<float>(viewList.size());
    const float buttonWidth = (width - 2.0f * pad - gap * (count - 1.0f)) / count;
    const float buttonHeight = height() - 2.0f * pad;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    for (size_t i = 0; i < viewList.size(); ++i) {
        const ImVec2 at(pos.x + pad + i * (buttonWidth + gap), pos.y + pad);
        ImGui::SetCursorScreenPos(at);
        ImGui::PushID(static_cast<int>(i));
        const View::TabColours colours = viewList[i]->tabColours();
        const bool current = i == currentIndex;
        if (colours.count == 0) {
            if (widgets::button("view", viewList[i]->name(), ImVec2(buttonWidth, buttonHeight), current)) {
                if (current) viewList[i]->home();   // its tab again: the view from its start
                currentIndex = i;
            }
            ImGui::PopID();
            continue;
        }
        // A coloured tab: its colours in bands, full strength when chosen and softened over
        // the page otherwise, the name in whatever reads on them.
        if (ImGui::InvisibleButton("view", ImVec2(buttonWidth, buttonHeight)) && widgets::isTap()) {
            if (current) viewList[i]->home();   // its tab again: the view from its start
            currentIndex = i;
        }
        const bool pressed = ImGui::IsItemActive();
        const float rounding = Theme::px(7.0f);
        const float bandW = buttonWidth / static_cast<float>(colours.count);
        const float bandH = buttonHeight / static_cast<float>(colours.count);
        const float strength = current ? 1.0f : (pressed ? 0.75f : 0.45f);
        for (int b = 0; b < colours.count; ++b) {
            const ImU32 colour = Theme::mix(Theme::background(), colours.bands[static_cast<std::size_t>(b)], strength);
            const bool last = b == colours.count - 1;
            ImVec2 min, max;
            ImDrawFlags corners = ImDrawFlags_RoundCornersNone;
            if (colours.across) {   // stripes, top to bottom
                min = ImVec2(at.x, at.y + bandH * static_cast<float>(b));
                max = ImVec2(at.x + buttonWidth, last ? at.y + buttonHeight : min.y + bandH);
                if (b == 0) corners |= ImDrawFlags_RoundCornersTop;
                if (last) corners |= ImDrawFlags_RoundCornersBottom;
            } else {
                min = ImVec2(at.x + bandW * static_cast<float>(b), at.y);
                max = ImVec2(last ? at.x + buttonWidth : min.x + bandW, at.y + buttonHeight);
                if (b == 0) corners |= ImDrawFlags_RoundCornersLeft;
                if (last) corners |= ImDrawFlags_RoundCornersRight;
            }
            drawList->AddRectFilled(min, max, colour, rounding, corners);
        }
        if (current)
            drawList->AddRect(at, ImVec2(at.x + buttonWidth, at.y + buttonHeight), Theme::ink(Theme::enabledAlpha), rounding,
                              Theme::px(2.0f));
        // the text colour that reads on the band under the middle of the name
        const ImU32 under = Theme::mix(Theme::background(), colours.bands[static_cast<std::size_t>(colours.count / 2)], strength);
        // a long name (SEQUENCE) in a smaller font rather than cut short
        float fontSize = ImGui::GetFontSize();
        const float room = buttonWidth - Theme::px(6.0f), wide = widgets::textSize(viewList[i]->name(), fontSize).x;
        if (wide > room) fontSize = std::max(fontSize * 0.68f, fontSize * room / wide);
        widgets::textCentered(at, ImVec2(at.x + buttonWidth, at.y + buttonHeight), viewList[i]->name(),
                              fontSize, Theme::contrastOn(under));
        ImGui::PopID();
    }
}

bool MenuBar::select(const char* name)
{
    for (size_t i = 0; i < viewList.size(); ++i) {
        const char* alias = viewList[i]->alias();
        if (strcasecmp(viewList[i]->name(), name) == 0 || (alias && strcasecmp(alias, name) == 0)) {
            currentIndex = i;
            viewList[i]->selectInside(name);   // MIX: its own MIX tab too
            return true;
        }
    }
    for (size_t i = 0; i < viewList.size(); ++i)   // a page under a tab of its own (ROUTING, under MIX)
        if (viewList[i]->selectInside(name)) {
            currentIndex = i;
            return true;
        }
    return false;
}
