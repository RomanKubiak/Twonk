#pragma once

#include "MIDI/LiveKeys.hpp"
#include "PolySeq.hpp"
#include "UI/Widgets/Keyboard.hpp"
#include "UI/Widgets/Neon.hpp"
#include "imgui.h"

#include <array>
#include <bitset>
#include <vector>

class CellRack;

/// @file PolySeqView.hpp
/// @brief What is under a synth of the POLY page: its keyboard or its step sequencer.

/// @brief What is under a synth of the POLY page: its keyboard with the wheels, or its sequencer (PolySeq).
///
/// The sequencer is written with the keyboard under it: the steps chosen on the ruler (a tap, or a drag over as many as the
/// notes are to last) take the keys touched, all of a chord at once; a key touched again comes out. A note's end is dragged
/// to make it longer, its body to move it; LINK does it to the whole chord.
class PolySeqView {
public:
    /// @brief Over @p rack (not owned), whose POLY cells its keys play.
    explicit PolySeqView(CellRack& rack) : rack(rack) {}
    /// @brief The keyboard, for synth @p index (from 0).
    void drawKeys(int index, ImVec2 pos, ImVec2 size);
    /// @brief The sequencer and the keys that write it; @p full: it has the page, with the recorder's row.
    void drawSequencer(int index, ImVec2 pos, ImVec2 size, bool& full);
    /// @brief Not drawn: what is held on the keys is let go.
    void release();

private:
    void play(int index, const std::bitset<128>& down);
    void select(const PolySeq& seq, int step);              ///< a step, its range as long as its notes
    void toolbar(PolySeq& seq, bool& full);
    void editRow(PolySeq& seq);
    void grid(PolySeq& seq, float top, float height, bool full);
    void keys(int index, PolySeq& seq, float top, float height);
    void keep(const PolySeq& seq);                          ///< for UNDO, before a change
    std::vector<int> chord(int root) const;

    CellRack& rack;
    widgets::Neon ui;
    std::array<widgets::Keyboard, 4> boards{};
    int on = -1;                       ///< the synth whose keys these are
    int shownFor = -1;                 ///< the synth whose sequencer was drawn last
    std::bitset<128> heldBefore;       ///< the fingers on the keys that write
    std::bitset<128> down;             ///< sounding from the screen
    std::array<float, 4> pitch{0.5f, 0.5f, 0.5f, 0.5f}, mod{};
    live::Follow follow;

    // the sequencer's hand, one a synth
    struct Hand {
        int from = 0, to = 0;          ///< the steps chosen
        int first = 0, view = 16;      ///< the steps shown
        std::vector<PolySeq::Grid> undo;
    };
    std::array<Hand, 4> hands{};
    Hand& hand() { return hands[static_cast<std::size_t>(on < 0 ? 0 : on)]; }
    bool link = true, following = true, write = true, next = false, wrote = false;
    int chordKind = 0, inversion = 0, velocity = 100;
    double sure = 0.0;                 ///< CLEAR was tapped
    std::vector<std::pair<int, PolySeq::Note>> clip;
    int clipSteps = 0;
    // a drag on the grid
    enum class Drag { none, range, longer, body } drag = Drag::none;
    int dragLane = 0, dragStep = 0, dragAt = 0;
    PolySeq::Grid before{};
};
