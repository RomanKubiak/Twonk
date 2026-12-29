#pragma once

#include "Sequencer.hpp"
#include "UI/Theme.hpp"

#include <algorithm>

/// @file StepGrid.hpp
/// @brief Where the columns and rows of the x0x screen lie.

/// @brief Column layout shared by the position row and the x0x view so both line up.
///
/// Equal columns: the first for the track's options hexagon, then one per step of the current
/// page. Rows are as tall as a pointy-top hexagon filling the column width. All methods are pure
/// layout helpers in design pixels scaled through @ref Theme.
class StepGrid {
public:
    static constexpr int columns = Sequencer::stepsPerPage + 1;  ///< Options column + one per step.

    /// @brief Outer margin on each side, in pixels.
    static float margin() { return Theme::px(6.0f); }

    /// @brief Width of one column given the total row width.
    static float cellWidth(float totalWidth) { return (totalWidth - 2.0f * margin()) / columns; }

    /// @brief X of the header (options) column.
    static float headerX(float originX) { return originX + margin(); }

    /// @brief X of a step column.
    /// @param originX    Left edge of the grid in pixels.
    /// @param totalWidth Total grid width in pixels.
    /// @param step       Zero-based step index within the page.
    static float stepX(float originX, float totalWidth, int step)
    {
        return originX + margin() + cellWidth(totalWidth) * (step + 1);
    }

    /// @brief Row height for the given total width (pointy-top hexagon: width * 2 / sqrt(3)), but
    ///        no taller than `maxRow`: on a wide screen the columns are wide, and rows that
    ///        tall would leave room for only a few tracks. The hexagons then fit the height, with
    ///        air between them.
    static float rowHeight(float totalWidth)
    {
        return std::min(cellWidth(totalWidth) * 1.1547f, Theme::px(maxRow));
    }

    static constexpr float maxRow = 76.0f;   ///< Design pixels: about 20 mm on the 21" panel.
};
