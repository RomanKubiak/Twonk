#pragma once

#include "PolySeqView.hpp"
#include "CELLS/Synths.hpp"
#include "UI/View.hpp"
#include "UI/Widgets/DeviceTabs.hpp"

#include <vector>

class CellRack;
class Parameters;

/// @file PolyView.hpp
/// @brief The POLY page.

/// @brief The POLY page: polyphonic synths that are cells, a tab each, added and removed on demand.
///
/// Up to synths::each at once, whichever each is (CellRack::polyNames; today the JD-990, the M1, the Virus C, the VALVE, the PRO-600, the DEXED and the PPG WAVE). Which is
/// the parameter "poly.N.synth"; its cell runs in a slot of its own (CellRack::polySlot) while there
/// is one. Each has a mixer strip, a MIDI destination and a sequencer target, and a controller plays
/// the one shown.
class PolyView : public View {
public:
    /// @brief The page. @p params say which synths there are, @p rack runs their cells; neither is owned.
    PolyView(Parameters& params, CellRack& rack);

    const char* name() const override { return "POLY"; }
    const char* alias() const override { return "jd990"; }
    LiveTarget liveTarget() const override;   ///< the synth shown; nothing of its own when there is none
    /// @brief The JD-990's four tones: pink, cyan, yellow, green.
    TabColours tabColours() const override
    {
        return {{IM_COL32(255, 60, 200, 255), IM_COL32(40, 220, 255, 255), IM_COL32(250, 220, 60, 255), IM_COL32(70, 230, 110, 255)}, 4};
    }
    void draw(ImVec2 pos, ImVec2 size) override;
    void left() override { hands.release(); }

private:
    int current() const;   ///< the one shown, the first there is when that is gone; -1 none

    Parameters& params;
    CellRack& rack;
    int which = 0;
    PolySeqView hands;                    ///< what is under the synth: its keys, or its sequencer
    enum Lower { none, keys, sequencer };
    Lower lower = keys;
    bool full = false;                    ///< the sequencer has the page
    widgets::DeviceTabs tabs;
};
