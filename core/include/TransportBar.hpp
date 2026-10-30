#pragma once

#include "Sequencer.hpp"
#include "SystemStats.hpp"
#include "Transport.hpp"

#include "imgui.h"

class Parameters;

/// @brief Top bar: play/pause, stop, tempo, sync source and the bar.beat.step readout.
class TransportBar {
public:
    /// @brief Construct bound to the transport it controls, the sequencer it reads and the parameters
    ///        the tempo is edited through (none owned).
    TransportBar(Transport& transport, Sequencer& sequencer, Parameters& params);

    /// @brief Bar height in pixels.
    static float height();

    /// @brief Draw the bar and handle the transport controls.
    /// @param pos   Top-left corner in pixels.
    /// @param width Bar width in pixels.
    void draw(ImVec2 pos, float width);

private:
    Transport& transport;  ///< Controlled transport (not owned).
    Sequencer& sequencer;  ///< Sequencer read for the position readout (not owned).
    Parameters& params;    ///< Parameters the tempo is edited through (not owned).
    SystemStats stats;     ///< CPU/memory meter shown in the bar.
};
