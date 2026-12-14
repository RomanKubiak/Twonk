#pragma once

#include "imgui.h"

#include <cstdint>

/// @file Fader.hpp
/// @brief Vertical channel fader, a touch bar that can carry the channel's level meter.

namespace widgets {

/// @brief A level drawn inside a fader, each value in [0, 1] of the fader's own scale.
struct FaderMeter {
    float peak = 0.0f;     ///< Peak level.
    float rms = 0.0f;      ///< RMS level.
    float hold = 0.0f;     ///< Held peak, drawn as a line (0 = none).
    ImU32 color = 0;       ///< Colour of the level.
    bool clipped = false;  ///< Light the clip strip at the top.
};

/// @brief How a fader is drawn.
struct FaderLook {
    const FaderMeter* meter = nullptr;  ///< Level to draw in the bar, or nullptr.
    float mark = -1.0f;                 ///< Position of a reference tick such as 0 dB, or < 0 for none.
    const char* text = nullptr;         ///< Readout drawn at the top of the bar, or nullptr.
    bool thumb = false;                 ///< A thin bar: the level fills it and a thumb marks the value.
};

/// @brief Vertical fader: the whole bar is the control and the value a fill with a line on top.
///        The value follows the finger's movement rather than jumping to where it landed, so
///        touching a fader does not change the level.
/// @param id      ImGui id.
/// @param size    Fader size in pixels.
/// @param value01 In/out value in [0, 1], 1 at the top; updated while the finger moves.
/// @param look    Meter, reference tick and readout.
/// @return @c true while the finger is moving it (so the caller writes the parameter).
bool fader(const char* id, ImVec2 size, float* value01, const FaderLook& look = {});

}  // namespace widgets
