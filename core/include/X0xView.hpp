#pragma once

#include "DrumSynthView.hpp"
#include "MidiTrackView.hpp"
#include "SamplerView.hpp"
#include "SequencerView.hpp"

/// @brief The x0x screen: every step-sequenced track on one grid - sampler, drum synth and MIDI.
///
/// The grid, gestures and step menu are the common ones; what a track is called, its colours,
/// its properties and its picker come from the screen of its kind, which this one keeps but no
/// longer shows on its own. ADD TRACK asks which kind the new track is.
class X0xView : public SequencerView {
public:
    /// @brief Construct over the sequencer, parameters and sample packs (none owned).
    X0xView(Sequencer& sequencer, Parameters& params, SamplePacks& packs);

    const char* name() const override { return "DRUMS"; }
    const char* alias() const override { return "sampler"; }   ///< what --view and the scripts call it
    /// @brief The TR-808's step buttons in their four groups: red, orange, yellow, cream.
    TabColours tabColours() const override { return sampler.tabColours(); }

    /// @brief Show a page of the drum synth tracks' properties (0-based, clamped).
    void setDrumPage(int page) { drums.setPage(page); }

protected:
    TrackNames trackNames(int index) const override { return kindView(index).trackNames(index); }
    const TrackPalette& trackPalette(int index) const override { return kindView(index).trackPalette(index); }
    void drawProperties(int index, ImVec2 pos, ImVec2 size) override;
    const char* pickerTitle() const override { return pickerHost ? pickerHost->pickerTitle() : ""; }
    int pickerCount(int index) const override { return pickerHost ? pickerHost->pickerCount(index) : 0; }
    int pickerCurrent(int index) const override { return pickerHost ? pickerHost->pickerCurrent(index) : -1; }
    std::string pickerName(int index, int item) const override { return pickerHost ? pickerHost->pickerName(index, item) : ""; }
    void pickerChoose(int index, int item) override
    {
        if (pickerHost)
            pickerHost->pickerChoose(index, item);
    }

private:
    /// @brief The screen of track @p index's kind.
    SequencerView& kindView(int index) const;

    mutable SamplerView sampler;
    mutable DrumSynthView drums;
    mutable MidiTrackView midi;
    SequencerView* pickerHost = nullptr;   ///< The kind whose panel opened the picker.
};
