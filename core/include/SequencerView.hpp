#pragma once

#include "Sequencer.hpp"
#include "View.hpp"

#include <vector>

// x0x step view: per track an options hexagon and 16 hexagon steps of the current page. Tapping
// the options hexagon slides the track's properties open below it, pushing the next tracks down.
class SequencerView : public View {
public:
    explicit SequencerView(Sequencer& sequencer);

    const char* name() const override { return "SEQUENCER"; }
    void draw(ImVec2 pos, ImVec2 size) override;

    void setExpanded(int trackIndex, bool expanded, bool animate = true);

private:
    float drawTrack(Track& track, int index, ImVec2 pos, float width);
    void drawHeader(Track& track, int index, ImVec2 pos, float width);
    void drawSteps(Track& track, ImVec2 pos, float width);
    void drawProperties(Track& track, ImVec2 pos, float width);

    Sequencer& sequencer;
    std::vector<bool> expanded;
    std::vector<float> expandAmount;
};
