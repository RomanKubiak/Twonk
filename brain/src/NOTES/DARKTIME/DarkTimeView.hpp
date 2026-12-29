#pragma once

#include <string>

#include "imgui.h"

class DarkTime;
class Parameter;
class Parameters;

/// @file DarkTimeView.hpp
/// @brief A Dark Time's panel, as the Doepfer's: black, between wooden cheeks.

/// @brief Draws one DarkTime on the NOTES page: the two rows of knobs with their LEDs and
///        switches, the bottom row's switches, CLOCK and PULSEWIDTH, the four buttons, and under
///        the panel where its rows play.
class DarkTimeView {
public:
    /// @brief A panel that finds its knobs in @p params (not owned).
    explicit DarkTimeView(Parameters& params) : params(params) {}
    /// @brief Draw @p dt, unit @p unit (from 0), at @p pos, and handle its touches. Every frame it is shown.
    void draw(DarkTime& dt, int unit, ImVec2 pos, ImVec2 size);

private:
    Parameter* p(int unit, const std::string& what) const;
    /// @brief A knob on the panel: its 0 - 10 scale round it, an LED over it when @p led.
    void knob(Parameter* q, ImVec2 centre, float r, bool led, bool lit);
    /// @brief A three- (or two-) position toggle: @p above, @p beside and @p below printed round it.
    void toggle(Parameter* q, ImVec2 centre, float nutR, const char* above, const char* beside, const char* below, int positions);
    /// @brief A black oval button, its name above. @return tapped.
    bool button(const char* id, ImVec2 centre, float w, const char* above);

    Parameters& params;
};
