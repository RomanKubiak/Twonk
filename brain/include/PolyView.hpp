#pragma once

#include "View.hpp"

class CellRack;
class Parameters;

/// @brief The POLY page: a polyphonic synth that is a cell, today the JD-990, its panel all over the page.
///
/// Which synth is the parameter "poly.1.synth", picked along the top; its cell runs in a slot of
/// its own (CellRack::polySlot) while one is. It has a mixer strip, a MIDI destination and a
/// sequencer target, all called POLY, and a controller plays it while the page is shown.
class PolyView : public View {
public:
    PolyView(Parameters& params, CellRack& rack) : params(params), rack(rack) {}

    const char* name() const override { return "POLY"; }
    const char* alias() const override { return "jd990"; }
    LiveTarget liveTarget() const override;
    /// @brief The JD-990's four tones: pink, cyan, yellow, green.
    TabColours tabColours() const override
    {
        return {{IM_COL32(255, 60, 200, 255), IM_COL32(40, 220, 255, 255), IM_COL32(250, 220, 60, 255), IM_COL32(70, 230, 110, 255)}, 4};
    }
    void draw(ImVec2 pos, ImVec2 size) override;

private:
    Parameters& params;
    CellRack& rack;
};
