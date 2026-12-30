#pragma once

#include "POLY/PolySeqView.hpp"
#include "Ton4ble.hpp"
#include "UI/View.hpp"
#include "UI/Widgets/Keyboard.hpp"
#include "UI/Widgets/Neon.hpp"
#include "UI/Widgets/PathPicker.hpp"

#include <functional>
#include <map>
#include <string>
#include <vector>

/// @file Ton4bleView.hpp
/// @brief The TON4BLE page: the grid of clips, a clip's editor, the songs.

/// @brief The TON4BLE page (Ton4ble plays it): the grid with the chosen clip's editor under it, or the song's timeline.
class Ton4bleView final : public View {
public:
    /// @brief A sequencer elsewhere that a clip can hold back.
    struct Source {
        std::string key, name;    ///< Ton4ble::passes's key; as shown
        bool notes = false;       ///< its pattern can be copied into a clip of notes
    };
    /// @brief What the page asks the app for. All of them set before it is drawn.
    struct World {
        std::function<widgets::PathEntries()> targets;                       ///< where notes can go: keys are Ton4ble::Target::save's
        std::function<std::string(const Ton4ble::Target&)> targetName;       ///< "PRO-ONE", short
        std::function<widgets::PathEntries()> knobs;                         ///< what a curve can turn; a MIDI output as "cc:<destination>"
        std::function<std::string(const std::string& key)> knobName;         ///< "PRO-ONE CUTOFF", short
        std::function<std::vector<Source>()> sources;
        std::function<std::string(const std::string& key)> copy;             ///< a source's pattern as a clip's text, "" when there is none
        std::function<void(const Ton4ble::Target&, int note, int velocity)> play;   ///< now; velocity 0: let go
    };
    explicit Ton4bleView(Ton4ble& grid);
    World world;   ///< the app's

    const char* name() const override { return "TON4BLE"; }
    const char* alias() const override { return "clips"; }
    LiveTarget liveTarget() const override;   ///< what the chosen clip plays
    /// @brief The grid's clips, lit.
    TabColours tabColours() const override
    {
        return {{IM_COL32(255, 43, 214, 255), IM_COL32(33, 230, 255, 255), IM_COL32(255, 226, 52, 255), IM_COL32(61, 255, 110, 255), IM_COL32(138, 91, 255, 255)}, 5, true};
    }
    void draw(ImVec2 pos, ImVec2 size) override;
    void left() override;
    void demo();   ///< @brief Something in it, for the screenshots (TWONK_TON4BLE).

private:
    static ImU32 hue(int kind);
    std::string title(const Ton4ble::Clip& c) const;
    void header(float y, float h);
    void drawGrid(float top, float foot);
    void drawCell(int column, int row, float x, float y, float w, float h);
    void picture(const Ton4ble::Clip& c, float x, float y, float w, float h, ImU32 colour, double phase);
    void icon(int what, float x, float y, float r, ImU32 c);   ///< 0 start, 1 stop
    void choose(int column, int row);
    void drawNew(float top, float foot);
    void drawEditor(float top, float foot);
    void drawArp(Ton4ble::Clip& c, float top, float foot);
    void drawCurve(Ton4ble::Clip& c, float top, float foot);
    void drawSource(Ton4ble::Clip& c, float top, float foot);
    void drawSong(float top, float foot);
    void letGo();
    void pickTarget(Ton4ble::Clip& c);

    Ton4ble& grid;
    widgets::Neon ui;
    int columnPage = 0, firstRow = 0;
    int column = -1, row = -1;            ///< the cell chosen, -1 none
    bool full = false;                    ///< the editor has the page
    bool songPage = false;
    std::string clipboard;
    double sure = 0.0;                    ///< DELETE was tapped once, then
    Ton4ble::Target last;                 ///< what the last clip played, for the next one
    PolySeqView hands;                    ///< the notes' editor
    widgets::Keyboard board;
    std::bitset<128> struck;
    int struckCell = -1;
    int lastPoint = -1;                   ///< the curve's, under the finger
    int sourcePage = 0;
    // the song's timeline
    int bars = 16, firstBar = 0;          ///< shown
    int block = -1;                       ///< the one chosen
    enum class Drag { none, move, longer } drag = Drag::none;
    double grabbed = 0.0;                 ///< ticks from its start
    int dragged = 0;                      ///< which of @ref before's
    Ton4ble::Song before;                 ///< as it was when the drag began
    std::vector<std::pair<int, Ton4ble::Song>> undo;
};
