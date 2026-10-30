#pragma once

#include "Sequencer.hpp"
#include "Theme.hpp"

// Column layout shared by the position row and the x0x view, so both line up: equal columns,
// the first one for the track's options hexagon, then one per step of the current page.
// Rows are as tall as a pointy-top hexagon filling the column width.
class StepGrid {
public:
    static constexpr int columns = Sequencer::stepsPerPage + 1;

    static float margin() { return Theme::px(6.0f); }

    static float cellWidth(float totalWidth) { return (totalWidth - 2.0f * margin()) / columns; }

    static float headerX(float originX) { return originX + margin(); }

    static float stepX(float originX, float totalWidth, int step)
    {
        return originX + margin() + cellWidth(totalWidth) * (step + 1);
    }

    static float rowHeight(float totalWidth)
    {
        // pointy-top hexagon: height = width * 2 / sqrt(3)
        return cellWidth(totalWidth) * 1.1547f;
    }
};
