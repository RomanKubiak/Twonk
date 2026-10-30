#include "PlaceholderView.hpp"

#include "Theme.hpp"
#include "Widgets.hpp"

#include <utility>

PlaceholderView::PlaceholderView(std::string name, std::string description)
    : viewName(std::move(name))
    , viewDescription(std::move(description))
{
}

void PlaceholderView::draw(ImVec2 pos, ImVec2 size)
{
    const ImVec2 max(pos.x + size.x, pos.y + size.y);
    const ImVec2 titleMax(max.x, pos.y + size.y * 0.5f);
    Widgets::textCentered(pos, titleMax, viewName.c_str(), Theme::px(30.0f), Theme::ink(Theme::groupAlpha * 2.0f));
    Widgets::textCentered(ImVec2(pos.x, titleMax.y), ImVec2(max.x, titleMax.y + Theme::px(30.0f)),
                          viewDescription.c_str(), ImGui::GetFontSize(), Theme::ink(Theme::labelAlpha));
}
