#pragma once

#include "Sequencer.hpp"

#include "imgui.h"

// Thin row under the transport: page selector in the header column, and the global 1/16 position
// in the bar on the same columns as the steps below.
class PositionBar {
public:
    explicit PositionBar(Sequencer& sequencer);

    static float height();
    void draw(ImVec2 pos, float width);

private:
    Sequencer& sequencer;
};
