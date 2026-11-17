#pragma once

#include "View.hpp"

class Parameters;
class Parameter;
class Transport;

/// @brief The 303 screen: two Open303 voices, each with a SEQ page for its acid pattern and
/// a CONTROLS page of silver knobs.
///
/// SEQ works the way the 303's pattern write does: pick a step, play its note on the
/// keyboard - which writes it, opens its gate and moves on to the next step - and set its
/// octave, accent and slide with the buttons beside. The playing step is lit from the
/// transport, which the sequencers start and stop with.
class Tb303View : public View {
public:
    /// @brief Construct over the parameters the voices keep and the transport they follow.
    Tb303View(Parameters& params, Transport& transport);

    const char* name() const override { return "303"; }
    /// @brief Silver, as the 303's panel.
    TabColours tabColours() const override { return {{IM_COL32(199, 202, 207, 255)}, 1}; }
    void draw(ImVec2 pos, ImVec2 size) override;

private:
    void drawSequencer(ImVec2 pos, ImVec2 size);
    void drawControls(ImVec2 pos, ImVec2 size);
    /// @brief A parameter of the voice showing: "cutoff", "step.3.key", ...
    Parameter* param(const char* suffix) const;
    Parameter* stepParam(int step, const char* field) const;

    Parameters& params;
    Transport& transport;
    int voice = 0;           ///< 0 or 1
    int page = 0;            ///< 0 SEQ, 1 CONTROLS
    int selected = 0;        ///< the step being written
};
