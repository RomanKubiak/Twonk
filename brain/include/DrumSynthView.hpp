#pragma once

#include "SequencerView.hpp"

#include <vector>

class Parameter;

/// @brief The DRUMSYNTH screen: tracks playing a synthesized drum voice each.
///
/// The grid, gestures and step menu are the sampler's. A track's properties are split into pages
/// so that every control stays large enough for a finger without scrolling. The pages follow the
/// track's MODEL: ATTACK's (the RackAttack's) oscillators, mixer, filter, envelopes and LFOs,
/// BLAST's operator, second operator and effects, GEONKICK's kick and its three layers of three
/// oscillators, or WEIRDDRUMS' one page.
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
    std::string pickerListKey(int index) const override;
    int pickerCount(int index) const override;
    int pickerCurrent(int index) const override;
    std::string pickerName(int index, int item) const override;
    void pickerChoose(int index, int item) override;
    int pickerGroupCount(int index) const override;
    std::string pickerGroupName(int index, int group) const override;
    int pickerGroupOf(int index, int item) const override;

private:
    /// @brief A sound parameter of track @p index.
    Parameter& sound(int index, int param) const;
    /// @brief One hexagon slider, bound to sound parameter @p param.
    void hexParam(int index, int param, ImVec2 pos, ImVec2 size);
    /// @brief A row of hexagon sliders dividing the rectangle from @p x to @p in's right edge.
    void hexRow(int index, const int* list, int count, float x, const ImVec4& in);
    /// @brief The choices of option parameter @p param as a grid of buttons. @return their right edge.
    float optionGrid(int index, int param, int columns, float width, const ImVec4& in);
    void drawTrackPage(int index, ImVec2 pos, ImVec2 size);   ///< @brief Sequencing.
    /// @brief A titled box of hexagon sliders.
    struct ParamBox {
        const char* title;
        const int* params;
        int count;
    };
    /// @brief A row of boxes across @p pos .. @p size, each as wide as the sliders it holds.
    void boxRow(int index, const ParamBox* boxes, int count, ImVec2 pos, ImVec2 size);
    /// @brief ATTACK page @p page (1..5): oscillators, mixer, filter, envelopes and amplifier, LFOs.
    void drawAttackPage(int index, int page, ImVec2 pos, ImVec2 size);
    /// @brief The pages of the model track @p index plays, TRACK first.
    int pageCount(int index) const;
    void drawBlastVoicePage(int index, ImVec2 pos, ImVec2 size);  ///< @brief BLAST: instrument, operator, wave, envelope.
    void drawBlastModPage(int index, ImVec2 pos, ImVec2 size);    ///< @brief BLAST: the second operator, as the instrument has it.
    void drawBlastFxPage(int index, ImVec2 pos, ImVec2 size);     ///< @brief BLAST: tremolo, vibrato, drill, bend, freeze, wiggle.
    /// @brief Whether track @p index plays the BLAST model.
    bool blast(int index) const;
    /// @brief The model track @p index plays (DrumSynth::Model).
    int model(int index) const;
    /// @brief GEONKICK page @p page (1: the kick and its layers, 2..4: a layer's oscillators).
    void drawGeonkickPage(int index, int page, ImVec2 pos, ImVec2 size);
    /// @brief WEIRDDRUMS' page: oscillator, pitch, noise, output.
    void drawWeirdPage(int index, ImVec2 pos, ImVec2 size);
    /// @brief The top of the instrument: the MODEL choice and the model's preset button, in one row.
    void modelBar(int index, float x, float y, float width, float height);
    /// @brief The preset track @p index was last set from: its index in the whole table.
    int presetIndex(int index) const;
    /// @brief The presets of the model track @p index plays, as indexes in the whole table: the picker's list.
    const std::vector<int>& modelPresets(int index) const;
    /// @brief Everything at once, as knobs, the envelopes drawn over time: when the panel is big
    ///        enough (the big display) for the pages to be one view.
    void drawAll(int index, ImVec2 pos, ImVec2 size);
    /// @brief Knobs for @p list, spread across @p x0 .. @p x1, centred between @p y0 and @p y1.
    void knobRow(int index, const int* list, int count, float x0, float x1, float y0, float y1);
    /// @brief ATTACK envelope @p which (0, 1) over time in @p p0 .. @p p1: attack, decay to the
    ///        sustain in its shape, a held stretch, release.
    void drawEnvelope(int index, int which, ImVec2 p0, ImVec2 p1);

    int page = 0;  ///< Page of the properties being shown.
};
