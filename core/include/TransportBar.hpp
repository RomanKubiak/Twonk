#pragma once

#include "Sequencer.hpp"
#include "Transport.hpp"

#include "imgui.h"

// Top bar: play/pause, stop, tempo, sync source and the bar.beat.step readout.
class TransportBar {
public:
    TransportBar(Transport& transport, Sequencer& sequencer);

    static float height();
    void draw(ImVec2 pos, float width);

private:
    Transport& transport;
    Sequencer& sequencer;
};
