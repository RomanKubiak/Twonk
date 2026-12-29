#pragma once

#include "SequencerView.hpp"

/// @file MidiTrackView.hpp
/// @brief The MIDI tracks on the DRUMS screen.

/// @brief The MIDI tracks' part of the x0x screen: steps that play an external synth.
///
/// A MIDI track has everything a sampler track's steps have, as MIDI: the step's level scales
/// the velocity, its pitch moves the note, its DECAY lengthens or shortens the gate, STUTTER
/// repeats the note, and CUT / RESO go out as controllers 74 / 71. Where the notes go is the
/// track's MIDI OUT: a destination (ODDY, EVO, EXT A-D), a channel and a note.
class MidiTrackView : public SequencerView {
public:
    /// @brief Construct over the sequencer and parameters (not owned).
    MidiTrackView(Sequencer& sequencer, Parameters& params);

    const char* name() const override { return "MIDI"; }

protected:
    TrackNames trackNames(int index) const override;
    const TrackPalette& trackPalette(int index) const override;
    void drawProperties(int index, ImVec2 pos, ImVec2 size) override;
    const char* pickerTitle() const override { return "MIDI OUT"; }
    int pickerCount(int index) const override;
    int pickerCurrent(int index) const override;
    std::string pickerName(int index, int item) const override;
    void pickerChoose(int index, int item) override;
};
