#include "PlaceholderView.hpp"

#include "Theme.hpp"
#include "Widgets.hpp"

#include <utility>

/// @file PlaceholderView.cpp
/// @brief The empty page drawn.

PlaceholderView::PlaceholderView(std::string name, std::string description, ImU32 colour)
    : viewName(std::move(name))
    , viewDescription(std::move(description))
    , tabColour(colour)
{
}

View::TabColours PlaceholderView::tabColours() const
{
    TabColours colours;
    if (tabColour != 0) {
        colours.bands[0] = tabColour;
        colours.count = 1;
    }
    return colours;
}

void PlaceholderView::draw(ImVec2 pos, ImVec2 size)
{
    const ImVec2 max(pos.x + size.x, pos.y + size.y);
    const ImVec2 titleMax(max.x, pos.y + size.y * 0.5f);
    widgets::textCentered(pos, titleMax, viewName.c_str(), Theme::px(30.0f), Theme::ink(Theme::groupAlpha * 2.0f));
    widgets::textCentered(ImVec2(pos.x, titleMax.y), ImVec2(max.x, titleMax.y + Theme::px(30.0f)),
                          viewDescription.c_str(), ImGui::GetFontSize(), Theme::ink(Theme::labelAlpha));
}
