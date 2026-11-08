#include "PositionBar.hpp"

#include "StepGrid.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <cstdio>

PositionBar::PositionBar(Sequencer& sequencer)
    : sequencer(sequencer)
{
}

float PositionBar::height()
{
    return Theme::px(30.0f);
}

void PositionBar::draw(ImVec2 pos, float width)
{
    const float pad = Theme::px(4.0f);
    const float rowHeight = height() - 2.0f * pad;
    const float cellWidth = StepGrid::cellWidth(width);

    // page selector in the options column: tap steps through the pages
    char label[16];
    std::snprintf(label, sizeof label, "P%d", sequencer.page() + 1);
    ImGui::SetCursorScreenPos(ImVec2(StepGrid::headerX(pos.x) + Theme::px(2.0f), pos.y + pad));
    if (widgets::button("page", label, ImVec2(cellWidth - Theme::px(4.0f), rowHeight)))
        sequencer.setPage((sequencer.page() + 1) % Sequencer::pageCount);

    // global position: one marker per 1/16 of the bar, under the step columns
    const int64_t globalStep = sequencer.globalStep();
    const int stepInBar = globalStep < 0 ? -1 : static_cast<int>(globalStep % Sequencer::stepsPerPage);
    const float radius = rowHeight * 0.36f;
    for (int column = 0; column < Sequencer::stepsPerPage; ++column) {
        const ImVec2 center(StepGrid::stepX(pos.x, width, column) + cellWidth * 0.5f, pos.y + height() * 0.5f);
        const bool grouped = (column / Sequencer::stepsPerBeat) % 2 == 0;
        ImU32 fill = Theme::ink(grouped ? Theme::groupAlpha : Theme::idleAlpha);
        if (column == stepInBar)
            fill = Theme::accent(Theme::enabledAlpha);
        widgets::hexMarker(center, radius, fill);
    }

    ImGui::GetWindowDrawList()->AddLine(ImVec2(pos.x, pos.y + height() - 1.0f),
                                        ImVec2(pos.x + width, pos.y + height() - 1.0f),
                                        Theme::ink(Theme::idleAlpha), 1.0f);
}
