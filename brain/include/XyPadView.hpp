#pragma once

#include "View.hpp"

class Parameters;
class XyPad;

/// @file XyPadView.hpp
/// @brief The small screen's XY PAD page: the pad, its mode and its take.

/// @brief The pad on the left (the point, the finger's trail, the take's path); on the right
/// the MODE (HOLD, SPRING, BOUNCE, KAOSS) with that mode's knobs, and the take's REC, PLAY,
/// SYNC, BARS and CLEAR. Route "xypad.x", "xypad.y" and "xypad.touch" on the ROUTES page.
class XyPadView : public View {
public:
    /// @brief Construct over the pad; @p source tells its finger from the other screens' (see XyPad::finger).
    XyPadView(XyPad& pad, Parameters& params, int source = 0);
    const char* name() const override { return "XY PAD"; }
    void draw(ImVec2 pos, ImVec2 size) override;

private:
    void drawPad(ImVec2 pos, float side);
    void settingKnob(const char* key, const char* label, ImVec2 pos, ImVec2 size);

    XyPad& pad;
    Parameters& params;
    int source;   ///< whose finger this view's is
};
