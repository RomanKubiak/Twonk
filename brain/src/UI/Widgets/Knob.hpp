#pragma once

#include "imgui.h"

/// @file Knob.hpp
/// @brief A silver rotary knob in the style of the TB-303's.

namespace widgets {

/// @brief How a knob looks: the 303's silver cap, or the TD-3-MO's black one with a red line.
enum class KnobStyle {
    silver, black,                     ///< the 303's and the TD-3-MO's
    red, blue, green, white, dark,     ///< a console's caps, each with a white line
    brown,                             ///< the console's LF cap
    evolver,                           ///< the Evolver's: black, knurled, a white line
    banded,                            ///< black in a solid band for a scale (@ref bandKnob)
};

/// @brief A silver (or black) knob over a 270-degree scale: the label above, the value below.
///
/// A finger dragged up turns it up and down turns it down, the way a pot is turned on a
/// touch screen; the whole knob's height is about a third of its travel, so fine settings
/// are a short drag and the full sweep a long one.
/// @param id    ImGui id.
/// @param size  The cell it fills, label and value included.
/// @param value In/out, 0..1.
/// @param label Drawn above, e.g. "CUT OFF FREQ".
/// @param text  Drawn below, e.g. "820 Hz".
/// @return @c true on every frame the value changed.
/// @param compact The knob right under its name and no value line: the value takes the name's
///                place while the knob is being turned, as on a panel where the scale says it.
/// @param scale  The ticks (a console's dots) round it; without them the knob takes their room.
/// @param style   Silver or black cap.
bool knob(const char* id, ImVec2 size, float* value, const char* label, const char* text,
          KnobStyle style = KnobStyle::silver, bool compact = false, bool scale = true);

/// @brief A knob without its name and value, for a panel that prints its own: a black cap with a
///        coloured pointer, in a solid band from 7 to 5 o'clock on which the panel puts numbers.
///        It turns as @ref knob does.
/// @param id     ImGui id.
/// @param centre The cap's, on the screen.
/// @param radius The cap's; the band reaches to @ref bandReach times that.
/// @param band   The band's colour; 0 for none.
/// @param mark   The pointer's.
/// @param cap    A coloured top, as on a big cutoff knob; 0 for the black one.
/// @param value  0..1, moved by the finger.
/// @return whether it was turned.
bool bandKnob(const char* id, ImVec2 centre, float radius, float* value, ImU32 band, ImU32 mark, ImU32 cap = 0);
constexpr float bandReach = 1.55f;   ///< how far out the band goes, in radii of the cap

}  // namespace widgets
