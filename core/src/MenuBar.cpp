#include "MenuBar.hpp"

#include "Theme.hpp"
#include "Widgets.hpp"

#include <strings.h>
#include <utility>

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

    for (size_t i = 0; i < viewList.size(); ++i) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad + i * (buttonWidth + gap), pos.y + pad));
        ImGui::PushID(static_cast<int>(i));
        if (widgets::button("view", viewList[i]->name(), ImVec2(buttonWidth, buttonHeight), i == currentIndex))
            currentIndex = i;
        ImGui::PopID();
    }
}

bool MenuBar::select(const char* name)
{
    for (size_t i = 0; i < viewList.size(); ++i) {
        if (strcasecmp(viewList[i]->name(), name) == 0) {
            currentIndex = i;
            return true;
        }
    }
    return false;
}
