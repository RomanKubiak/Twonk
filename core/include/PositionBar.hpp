#pragma once

#include "Sequencer.hpp"

#include "imgui.h"

/// @brief Thin row under the transport bar.
///
/// Holds the page selector in the header column and the global 1/16 position, laid out on the same
/// columns as the steps below (see @ref StepGrid) so they line up.
class PositionBar {
public:
    /// @brief Construct bound to the sequencer it reads (not owned; must outlive the bar).
    explicit PositionBar(Sequencer& sequencer);

    /// @brief Row height in pixels.
    static float height();

    /// @brief Draw the row.
    /// @param pos   Top-left corner in pixels.
    /// @param width Row width in pixels.
    void draw(ImVec2 pos, float width);

private:
    Sequencer& sequencer;  ///< Sequencer providing the page and position (not owned).
};
