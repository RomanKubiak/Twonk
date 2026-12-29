#pragma once

#include "SequencerView.hpp"

#include <functional>

/// @file MachineTrackView.hpp
/// @brief The drum machines' tracks on the DRUMS screen.

/// @brief The drum machines' part of the x0x screen: a track is one sound of a machine that is a cell.
///
/// A step has all the settings of the other tracks': its level is how hard it hits, STUTTER repeats it,
/// and PITCH, DECAY, CUT and RESO go to the machine's cell with the hit (src/CELLS/runtime/Hit.hpp), for that
/// one hit's voice. The sound itself is set on the machine's panel.
class MachineTrackView : public SequencerView {
public:
    /// @brief Over the sequencer and the parameters, neither owned.
    MachineTrackView(Sequencer& sequencer, Parameters& params);

    const char* name() const override { return "DRUM MACHINE"; }
    void setAudition(std::function<void(int track)> play) { audition = std::move(play); }   ///< @brief What HIT plays.

protected:
    TrackNames trackNames(int index) const override;
    const TrackPalette& trackPalette(int index) const override;
    void drawProperties(int index, ImVec2 pos, ImVec2 size) override;
    // its sound is the track's for good: nothing to pick
    const char* pickerTitle() const override { return "SOUND"; }
    int pickerCount(int) const override { return 0; }
    int pickerCurrent(int) const override { return -1; }
    std::string pickerName(int, int) const override { return ""; }
    void pickerChoose(int, int) override {}

private:
    std::function<void(int track)> audition;
};
