#pragma once

#include "SequencerView.hpp"

class Parameter;

/// @brief The DRUMSYNTH screen: tracks playing a synthesized drum voice each.
///
/// The grid, gestures and step menu are the sampler's. A track's properties are split into pages
/// so that every control stays large enough for a finger without scrolling.
class DrumSynthView : public SequencerView {
public:
    /// @brief Construct over the sequencer and parameters (not owned).
    DrumSynthView(Sequencer& sequencer, Parameters& params);

    const char* name() const override { return "DRUMSYNTH"; }

    /// @brief Show a page of the properties (0-based, clamped).
    void setPage(int page);

protected:
    TrackNames trackNames(int index) const override;
    const TrackPalette& trackPalette(int index) const override;
    void drawProperties(int index, ImVec2 pos, ImVec2 size) override;
    const char* pickerTitle() const override { return "PRESET"; }
    int pickerCount(int index) const override;
    int pickerCurrent(int index) const override;
    std::string pickerName(int index, int item) const override;
    void pickerChoose(int index, int item) override;

private:
    /// @brief A sound parameter of track @p index.
    Parameter& sound(int index, int param) const;
    /// @brief One hexagon slider, bound to sound parameter @p param.
    void hexParam(int index, int param, ImVec2 pos, ImVec2 size);
    /// @brief A row of hexagon sliders dividing the rectangle from @p x to @p in's right edge.
    void hexRow(int index, const int* list, int count, float x, const ImVec4& in);
    /// @brief The choices of option parameter @p param as a grid of buttons. @return their right edge.
    float optionGrid(int index, int param, int columns, float width, const ImVec4& in);
    void drawTrackPage(int index, ImVec2 pos, ImVec2 size);   ///< @brief Preset and sequencing.
    void drawTonePage(int index, ImVec2 pos, ImVec2 size);    ///< @brief Oscillator and its envelopes.
    void drawModPage(int index, ImVec2 pos, ImVec2 size);     ///< @brief FM and ring modulation.
    void drawNoisePage(int index, ImVec2 pos, ImVec2 size);   ///< @brief Noise, filter and drive.
    /// @brief Everything at once, as knobs, the envelopes drawn over time: when the panel is big
    ///        enough (the big display) for the pages to be one view.
    void drawAll(int index, ImVec2 pos, ImVec2 size);
    /// @brief Knobs for @p list, spread across @p x0 .. @p x1, centred between @p y0 and @p y1.
    void knobRow(int index, const int* list, int count, float x0, float x1, float y0, float y1);
    /// @brief An envelope over time in @p p0 .. @p p1: attack, decay to the sustain, a held
    ///        stretch, release - from the four parameters; @p amount (or -1) labels its depth.
    void drawEnvelope(int index, int attack, int decay, int sustain, int release, int amount, ImVec2 p0, ImVec2 p1);

    int page = 0;  ///< Page of the properties being shown.
};
