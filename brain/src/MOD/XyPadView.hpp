#pragma once

#include "UI/View.hpp"

#include <array>

class Parameters;
class XyPad;

/// @file XyPadView.hpp
/// @brief The XY PAD page: the pad, its mode and its take, in the glitch look.

/// @brief The pad on the left, 70 % of the page (the points, the fingers' trails, the take's
/// paths), up to three fingers at once, each its point and its colour; on the right the MODE
/// (HOLD, SPRING, BOUNCE, KAOSS) with that mode's knobs, and the take's REC, PLAY, SYNC, BARS and
/// CLEAR. Each point is a
/// hexagon that turns. Route "xypad.x" .. "xypad.turn3" on the ROUTES page.
class XyPadView : public View {
public:
    /// @brief Construct over the pad; @p source tells its fingers from the other screens' (see XyPad::finger).
    XyPadView(XyPad& pad, Parameters& params, int source = 0);
    const char* name() const override { return "XY PAD"; }
    void draw(ImVec2 pos, ImVec2 size) override;

    /// @brief Each point's colour: pink, cyan, lime.
    static unsigned colourOf(int point);

private:
    void drawPad(ImVec2 pos, ImVec2 size);
    void fingers(ImVec2 pos, ImVec2 size);
    void settingKnob(const char* key, const char* label, ImVec2 pos, ImVec2 size);

    XyPad& pad;
    Parameters& params;
    int source;   ///< whose fingers this view's are
    static constexpr long long none = -2;
    std::array<long long, 3> held{none, none, none};   ///< the finger on each point (-1: the first, ImGui's), or none
};
