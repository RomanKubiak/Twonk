#pragma once

#include "MIDI/LiveKeys.hpp"
#include "PolySeq.hpp"
#include "UI/View.hpp"
#include "UI/Widgets/Keyboard.hpp"
#include "UI/Widgets/Neon.hpp"
#include "imgui.h"

#include <array>
#include <bitset>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

/// @file PolySeqView.hpp
/// @brief What is under a synth of the POLY page or a chip of the CHIP page: its keyboard or its step sequencer.

/// @brief What is under a synth of the POLY page or a chip of the CHIP page: its keyboard with the wheels, or its sequencer
///        (PolySeq). A clip of notes on the TON4BLE page is written with the sequencer too.
///
/// The sequencer is written with the keyboard under it: the steps chosen on the ruler (a tap, or a drag over as many as the
/// notes are to last) take the keys touched, all of a chord at once; a key touched again comes out. A note's end is dragged
/// to make it longer, its body to move it; LINK does it to the whole chord.
class PolySeqView {
public:
    /// @brief What it is shown for.
    struct Seat {
        int id = 0;               ///< another one, another hand: what is chosen, the octave, UNDO
        PolySeq* seq = nullptr;   ///< not owned
        View::LiveTarget plays;   ///< what a controller plays with it: those notes light the keys
        std::string owner;        ///< the recorder's name for it
        bool clip = false;        ///< it is started by a clip: no PLAY of its own, FULL is the page's
    };
    using Find = std::function<Seat(int index)>;   ///< who @c index is
    using Play = std::function<void(int index, const unsigned char* bytes, int count)>;   ///< a message of its keys and wheels, now
    /// @brief Its keys play through @p play; @p find has whom an index means; @p wheels: whether they take the wheels.
    PolySeqView(Find find, Play play, bool wheels = true) : find(std::move(find)), send(std::move(play)), wheels(wheels) {}
    static Seat device(int index);   ///< @brief The seat of one of the devices' own (PolySeq::of).
    /// @brief The keyboard, for device @p index (from 0).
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

    Find find;
    Play send;
    bool wheels;
    Seat seat;                         ///< the one drawn now
    widgets::Neon ui;
    std::map<int, widgets::Keyboard> boards;
    int on = -1;                       ///< the synth whose keys these are
    int shownFor = -1;                 ///< the synth whose sequencer was drawn last
    std::bitset<128> heldBefore;       ///< the fingers on the keys that write
    std::bitset<128> down;             ///< sounding from the screen
    struct Wheels { float pitch = 0.5f, mod = 0.0f; };
    std::map<int, Wheels> turned;
    live::Follow follow;

    // the sequencer's hand, one a synth
    struct Hand {
        int from = 0, to = 0;          ///< the steps chosen
        int first = 0, view = 16;      ///< the steps shown
        std::vector<PolySeq::Grid> undo;
    };
    std::map<int, Hand> hands;
    Hand& hand() { return hands[on]; }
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
