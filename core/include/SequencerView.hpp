#pragma once

#include "Sequencer.hpp"
#include "View.hpp"

#include <vector>

class Parameters;

/// @brief x0x step view: per track an options hexagon and 16 hexagon steps of the current page.
///
/// Tapping the options hexagon slides the track's properties open below it, pushing the next
/// tracks down (@ref expandAmount animates the slide).
class SequencerView : public View {
public:
    /// @brief Construct bound to the sequencer it edits and the parameters its properties panel
    ///        drives (neither owned; both must outlive the view).
    SequencerView(Sequencer& sequencer, Parameters& params);

    const char* name() const override { return "SEQUENCER"; }
    void draw(ImVec2 pos, ImVec2 size) override;

    /// @brief Open or close a track's properties panel.
    /// @param trackIndex Track to change.
    /// @param expanded   Target open state.
    /// @param animate    Slide into the new state instead of snapping.
    void setExpanded(int trackIndex, bool expanded, bool animate = true);

private:
    /// @brief Draw one track row; returns its height so the next row can stack below.
    float drawTrack(Track& track, int index, ImVec2 pos, float width);
    void drawHeader(Track& track, int index, ImVec2 pos, float width);      ///< @brief Track name + options hexagon.
    void drawSteps(Track& track, ImVec2 pos, float width);                  ///< @brief The 16 step hexagons.
    void drawProperties(int index, ImVec2 pos, float width); ///< @brief The slide-open properties panel (all parameters).

    Sequencer& sequencer;             ///< Edited sequencer (not owned).
    Parameters& params;               ///< Parameters the properties panel edits (not owned).
    std::vector<bool> expanded;       ///< Per-track target open state.
    std::vector<float> expandAmount;  ///< Per-track animation progress in [0, 1].
};
