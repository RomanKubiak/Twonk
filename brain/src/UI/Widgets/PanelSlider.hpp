#pragma once

#include "imgui.h"

#include <cstdint>

/// @file PanelSlider.hpp
/// @brief A synth panel's slider with a coloured cap.

namespace widgets {

/// @brief The colour of a panel slider's cap.
///
/// The hardware colour-codes its caps by what the slider does rather than by where it sits,
/// so the two oscillators, the modulation, the sample & hold and the envelopes each have
/// their own, and a glance at the panel tells you which part of the synth you are in.
enum class CapColour : std::uint8_t {
    blue,    ///< oscillator 1
    teal,    ///< oscillator 2
    salmon,  ///< modulation: the LFO and anything it drives
    yellow,  ///< sample & hold, and the clock dividers
    grey,    ///< noise, the filters and keyboard tracking
    red,     ///< the envelopes, the amplifier and the output
};

/// @brief A vertical panel slider in the style of a hardware synth front panel.
///
/// A thin travel slot with tick marks beside it and a tall capped lever riding on it,
/// rather than the filled bars used elsewhere in the app: a panel full of these reads as a
/// row of positions at a glance, which is the whole point of a layout like the Odyssey's.
///
/// @param id      ImGui id.
/// @param size    Area for the slider; the travel is its height.
/// @param value01 Value in [0, 1], bottom to top. Updated while dragged.
/// @param colour  Which cap colour to use.
/// @param bipolar Draw the cap's trail from the centre rather than the bottom.
/// @param valueText Reading to show beside the cap, or nullptr. It rides with the cap -
///        above it in the lower half of the travel, below it in the upper half - so it
///        stays on the slider and never falls off either end.
/// @return @c true while it is being dragged.
bool panelSlider(const char* id, ImVec2 size, float* value01, CapColour colour,
                 bool bipolar = false, const char* valueText = nullptr);

}  // namespace widgets
