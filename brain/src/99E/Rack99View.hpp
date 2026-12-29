#pragma once

#include "Rack99.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "UI/View.hpp"

class CellRack;
class Parameters;

/// @file Rack99View.hpp
/// @brief The 99€ page: the modular rack's panel.

/// @brief The 99€ page: a modular rack - modules side by side, patched with cables that carry audio, CV, gates,
///        triggers and clock.
///
/// The rack is one cell (src/99E/MODULAR), so a cable is heard sample by sample, whichever modules it joins; the whole
/// page is its panel. It is switched on and off here: off, the project has none, and everything it was set to is let
/// go (App::followRack). See Rack99.hpp for what it exchanges with the rest.
class Rack99View : public View {
public:
    /// @brief The page. @p params has its switch, @p rack its panel; neither is owned.
    Rack99View(Parameters& params, CellRack& rack) : params(params), rack(rack) {}

    const char* name() const override { return e99::name; }
    const char* alias() const override { return "99E"; }
    /// @brief The rack on its MIDI channel 1 while it is on.
    LiveTarget liveTarget() const override
    {
        LiveTarget t;
        if (e99::now().here) t.kind = LiveTarget::instrument, t.target = Seq1601::rack1;
        return t;
    }
    /// @brief Four patch cables.
    TabColours tabColours() const override
    {
        return {{IM_COL32(255, 43, 214, 255), IM_COL32(33, 230, 255, 255), IM_COL32(255, 226, 52, 255), IM_COL32(61, 255, 110, 255)}, 4, true};
    }
    void draw(ImVec2 pos, ImVec2 size) override;

private:
    Parameters& params;
    CellRack& rack;
};
