#pragma once

#include "imgui.h"

#include <functional>
#include <string>
#include <vector>

class Engine;

/// @file SlicerView.hpp
/// @brief The SLICER's tab on the LOOP page.

/// @brief The LOOP page's SLICER tab: the sample cut into slices, each on a key (Slicer.hpp).
///
/// Across the top, the sample (from the loop editor's SEND, or a WAV) and the ways to chop it:
/// at its hits, into equal parts, on its beats, or by ear - AUDITION plays it and CHOP cuts where
/// it is. Under them the waveform with its slices: tap one to hear it, drag a cut to move it, or
/// with CUT on, tap to cut there. The pads play the slices. Below, the settings: the sample's,
/// which every slice has, or a slice's, where whatever is turned is locked to that slice
/// (double-tap a knob to give it back to the sample).
class SlicerView {
public:
    explicit SlicerView(Engine& engine) : engine(engine) {}   ///< @param engine not owned.
    /// @brief Where WAVs are loaded from.
    void setFolder(std::function<std::string()> f) { folder = std::move(f); }
    /// @brief Draw the tab into the box at @p pos of @p size, in screen pixels.
    void draw(ImVec2 pos, ImVec2 size);
    /// @brief Show slice @p s as the one being set (the SEND that just landed: -1, the sample).
    void select(int s) { selected = s; }

private:
    void drawHeader(ImVec2 pos, float width);
    void drawWave(ImVec2 p0, ImVec2 p1);
    void drawPads(ImVec2 p0, ImVec2 p1);
    void drawSettings(ImVec2 pos, ImVec2 size);
    /// @brief A field as a knob or a switch in a cell of @p size at the cursor.
    void field(int f, ImVec2 size);

    Engine& engine;
    std::function<std::string()> folder;
    int selected = -1;         ///< the slice being set, -1: the sample
    bool editSlice = false;    ///< the settings are the selected slice's (else the sample's)
    bool cutTool = false;      ///< a tap on the waveform cuts there
    bool snapZero = true;      ///< cuts land on a zero crossing
    int equalParts = 3;        ///< index into the equal choices
    int gridIndex = 1;         ///< index into the grid choices
    int sensitivity = 5;       ///< the hits' sensitivity, 1..10
    int dragging = -1;         ///< the cut being moved (its slice's index)
    int heldPad = -1;          ///< the slice whose pad (or waveform) is held
    int filePick = 0;
    std::vector<std::string> files;
    double filesListedAt = -10.0;
    std::string message;
};
