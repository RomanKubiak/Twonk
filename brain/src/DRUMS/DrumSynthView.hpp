#pragma once

#include <functional>
#include <map>
#include <array>

#include "SequencerView.hpp"

#include <vector>

class Parameter;

/// @file DrumSynthView.hpp
/// @brief The drum synth tracks on the DRUMS screen.

/// @brief The DRUMSYNTH screen: tracks playing a synthesized drum voice each.
///
/// The grid, gestures and step menu are the sampler's. A track's properties are split into pages
/// so that every control stays large enough for a finger without scrolling. The pages follow the
/// track's MODEL: ATTACK's (the RackAttack's) oscillators, mixer, filter, envelopes and LFOs,
/// BLAST's operator, second operator and effects, GEONKICK's kick and layers and its three
/// oscillators, or WEIRDDRUMS' one page. On the big display everything is one view; GEONKICK
/// and WEIRD have panels of their own there and on their pages (DrumModelPanels.cpp): silver
/// knobs and option buttons as the insert effects' cells have, a colour to each section.
class DrumSynthView : public SequencerView {
public:
    /// @brief Construct over the sequencer and parameters (not owned).
    DrumSynthView(Sequencer& sequencer, Parameters& params);

    const char* name() const override { return "DRUMSYNTH"; }

    /// @brief Show a page of the properties (0-based, clamped).
    void setPage(int page);
    /// @brief What plays track @p track once, to hear a preset as it is picked (the App's engine).
    void setAudition(std::function<void(int track)> play) { audition = std::move(play); }
    /// @brief Track @p track's level now (left, right peaks) and whether it clips.
    using Levels = std::function<std::array<float, 2>(int track, bool& clipped)>;
    /// @brief Where the levels come from (the App's engine), for the BELL's meter and its picture's strike.
    void setLevels(Levels read) { levels = std::move(read); }

protected:
    TrackNames trackNames(int index) const override;
    const TrackPalette& trackPalette(int index) const override;
    void drawProperties(int index, ImVec2 pos, ImVec2 size) override;
    const char* pickerTitle() const override { return modelPicker ? "MODEL" : "PRESET"; }
    std::string pickerListKey(int index) const override;
    int pickerCount(int index) const override;
    int pickerCurrent(int index) const override;
    std::string pickerName(int index, int item) const override;
    void pickerChoose(int index, int item) override;
    bool pickerStaysOpen(int) const override { return !modelPicker; }   // a model leads on to its presets
    std::string pickerBackName(int) const override { return modelPicker ? "" : "< MODELS"; }
    void pickerBack(int) override { modelPicker = true; }
    int pickerGroupCount(int index) const override;
    std::string pickerGroupName(int index, int group) const override;
    int pickerGroupOf(int index, int item) const override;

private:
    bool modelPicker = false;            ///< the picker lists the models, not the model's presets
    std::function<void(int)> audition;   ///< see setAudition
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
    /// @brief GEONKICK's panel, all on one screen: the kick, its filter, distortion and humanize,
    ///        the three layers, and the oscillators of the layer chosen (DrumModelPanels.cpp).
    ///        @p part: -1 all of it (the big display), 0 the kick and layers, 1..3 one oscillator of
    ///        the layer shown (pages, on a smaller screen).
    void drawGeonkickPanel(int index, ImVec2 pos, ImVec2 size, int part = -1);
    /// @brief GEONKICK's LAYERS section: a button each to show its oscillators, ON, AMP.
    void geonkickLayers(int index, ImVec2 pos, ImVec2 size);
    /// @brief WEIRDDRUMS' panel, all on one screen: oscillator, pitch, LFO, noise, output.
    void drawWeirdPanel(int index, ImVec2 pos, ImVec2 size);
    /// @brief BELL's panel (BellPanel.cpp): Nijimon Bell's editor in the glitch style.
    void drawBellPanel(int index, ImVec2 pos, ImVec2 size);
    /// @brief What the BELL panel keeps of a track between frames.
    struct BellState {
        float last = 0.0f;         ///< the level last frame
        float struck = -10.0f;     ///< when it last jumped (a hit): the picture tears
        float smoke = 0.0f;        ///< the burnout, 1 on a hit, dying away
        float clipUntil = 0.0f;    ///< CLIP stays lit until then
    };
    std::map<int, BellState> bellStates;
    Levels levels;   ///< see setLevels
    /// @brief A section of a model panel: what it holds, in the colour that marks it.
    struct Section {
        const char* title;
        ImU32 colour;
        const int* buttons;   ///< option parameters, as buttons: a toggle (OFF/ON) as one ON button
        int buttonCount;
        int columns;          ///< of the buttons
        float buttonW;        ///< the buttons' width, in unscaled pixels (0: none)
        const int* knobs;
        int knobCount;
        int graph = -1;        ///< WEIRD's envelope graph drawn before the knobs (0 oscillator, 1 noise), -1 none
        float graphW = 0.0f;   ///< its width, in unscaled pixels
    };
    /// @brief WEIRD's envelopes over time in @p p0 .. @p p1: @p which 0 the oscillator's level and
    ///        pitch sweep, 1 the noise's level; both on the time scale of the longer.
    void drawWeirdGraph(int index, int which, ImVec2 p0, ImVec2 p1);
    /// @brief MESH's panel (DrumModelPanels.cpp): the exciter, the body with its modes, the mesh,
    ///        their coupling, the output.
    void drawMeshPanel(int index, ImVec2 pos, ImVec2 size);
    /// @brief MESH's pictures in @p p0 .. @p p1: @p which 0 the body's modes over frequency, 1 the
    ///        mesh with where it is struck and heard.
    void drawMeshGraph(int index, int which, ImVec2 p0, ImVec2 p1);
    /// @brief ACOUSTIC's panel (DrumModelPanels.cpp): the drum and its measured modes, how it is
    ///        struck, its shell, its wires, the output. @p part: -1 all of it (the big display), 0
    ///        the drum and the stroke, 1 the rest (pages, on a smaller screen).
    void drawAcousticPanel(int index, ImVec2 pos, ImVec2 size, int part = -1);
    /// @brief ACOUSTIC's picture in @p p0 .. @p p1: the drum's modes over frequency, its noise behind them.
    void drawAcousticGraph(int index, ImVec2 p0, ImVec2 p1);
    /// @brief WEIRD's RAND: every control but LEVEL anywhere over its range.
    void randomizeWeird(int index);
    /// @brief A row of sections across @p pos .. @p size, each as wide as what it holds.
    void sectionRow(int index, const Section* sections, int count, ImVec2 pos, ImVec2 size);
    /// @brief The option parameters @p list as a grid of buttons in @p in, @p width wide. @return their right edge.
    float buttonGrid(int index, const int* list, int count, int columns, float width, const ImVec4& in);
    int gkLayerShown = 0;   ///< GEONKICK: the layer whose oscillators the panel shows
    /// @brief The top of the instrument: two buttons, MODEL and PRESET, each opening its list.
    void modelBar(int index, float x, float y, float width, float height);
    /// @brief The preset track @p index was last set from: its index in the whole table.
    int presetIndex(int index) const;
    /// @brief The presets of the model track @p index plays, as indexes in the whole table: the picker's list.
    const std::vector<int>& modelPresets(int index) const;
    /// @brief Everything at once, as knobs, the envelopes drawn over time: when the panel is big
    ///        enough (the big display) for the pages to be one view.
    void drawAll(int index, ImVec2 pos, ImVec2 size);
    /// @brief Knobs for @p list, spread across @p x0 .. @p x1, centred between @p y0 and @p y1.
    ///        Silver knobs (the insert effects' cells') when @p silver, else dark.
    void knobRow(int index, const int* list, int count, float x0, float x1, float y0, float y1, bool silver = false);
    /// @brief ATTACK envelope @p which (0, 1) over time in @p p0 .. @p p1: attack, decay to the
    ///        sustain in its shape, a held stretch, release.
    void drawEnvelope(int index, int which, ImVec2 p0, ImVec2 p1);

    int page = 0;  ///< Page of the properties being shown.
};
