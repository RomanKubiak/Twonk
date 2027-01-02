#pragma once

#include "DRUMS/Sequencer.hpp"

#include <functional>

class Arrange;

#include <cstdint>

#include "imgui.h"

/// @file PositionBar.hpp
/// @brief The row under the transport bar that shows where the pattern is.

/// @brief Thin row under the transport bar: where the pattern has got to.
///
/// One section per page, with the page being edited framed as a window over them and the
/// playhead running through whichever section it is in. Tapping a section moves the
/// window - it replaces the page button and the row of step dots that used to share this
/// row, and takes a third of the height they did.
class PositionBar {
public:
    /// @brief Construct bound to the sequencer it reads (not owned; must outlive the bar).
    /// @param song    The ARRANGE page's, whose whole length is shown beside the pages while SONG is on; a tap goes there.
    /// @param locate  Takes the song to a tick.
    PositionBar(Sequencer& sequencer, const Arrange& song, std::function<void(double)> locate);

    /// @brief Row height in pixels.
    static float height();

    /// @brief Draw the row.
    /// @param pos   Top-left corner in pixels.
    /// @param width Row width in pixels.
    void draw(ImVec2 pos, float width);

private:
    const Arrange& song;                     ///< not owned
    std::function<void(double)> locate;
    Sequencer& sequencer;  ///< Sequencer providing the page and position (not owned).
};
