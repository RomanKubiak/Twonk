#pragma once

#include "OdysseyLink.hpp"
#include "Seq1601.hpp"
#include "SynthPatches.hpp"
#include "SynthPlayer.hpp"
#include "Transport.hpp"
#include "View.hpp"

#include <array>
#include <cstdint>
#include <vector>

/// @file SynthView.hpp
/// @brief The SYNTH screen: a piano roll and a patch editor for the odyssey board.

/// @brief Edits and plays the four odyssey voices.
///
/// The roll is a piano roll rather than a step grid, because these voices are melodic and
/// duophonic: a note needs a pitch and a length, and two can sound at once. Notes that the
/// board would not sound - the middle of a chord of three or more, which the duophonic
/// rule leaves out - are drawn hollow instead of being silently accepted.
///
/// The Core holds the patches, not the board, so a session can carry them. They are pushed
/// over as soon as the board turns up, and whenever a control is touched.
class SynthView : public View {
public:
    /// @brief Construct the view.
    /// @param transport Play state, for stepping the roll.
    /// @param link      The board; may be disconnected.
    /// @param player    Holds the rolls and plays them.
    /// @param patches   The patches the Core holds for the board.
    /// @param seq       The step sequencer, which shares the screen with the roll.
    SynthView(Transport& transport, OdysseyLink& link, SynthPlayer& player, SynthPatches& patches,
              Seq1601& seq);

    const char* name() const override { return "ODDY"; }
    const char* alias() const override { return "synth"; }   ///< what --view and the scripts call it
    /// @brief A shade of brown.
    TabColours tabColours() const override { return {{IM_COL32(122, 80, 48, 255)}, 1}; }

    /// @brief Show a tab: 0 roll, then vco, mix, filt, env, mod, out.
    void setPage(int index);

    void draw(ImVec2 pos, ImVec2 size) override;

private:
    /// @brief Which editor page is showing.
    enum class Page { roll, seq, route, vco, lfo, vcf, mix, env, fx };
    static constexpr int pageCount = 9;

    void drawHeader(ImVec2 pos, ImVec2 size);

    /// @brief Draw the preset picker over the whole view.
    void drawPresetPicker(ImVec2 pos, ImVec2 size);
    void drawFooter(ImVec2 pos, ImVec2 size);
    void drawRoll(ImVec2 pos, ImVec2 size);

    /// @brief Draw a page of the panel: its modules, their sliders and switches.
    void drawPanel(ImVec2 pos, ImVec2 size);

    /// @brief Draw the step sequencer's stages: two rows of voltages and the gate buses.
    void drawSeq(ImVec2 pos, ImVec2 size);

    /// @brief Draw where the sequencer's outputs go, and who holds the notes.
    void drawSeqRoute(ImVec2 pos, ImVec2 size);

    /// @brief Draw one row of eight stages as its own module.
    /// @param rowIndex 0 for row A, 1 for row B.
    void drawSeqRow(int rowIndex, ImVec2 pos, ImVec2 size);

    /// @brief Draw one column of a module.
    /// @param columnPtr the Column to draw, kept opaque so the layout tables stay in the .cpp.
    /// @param pos top-left of the column.
    /// @param size column size.
    /// @param switchHeight height reserved for the switch row, the same for every column of
    ///        a module so the sliders match and the captions line up.
    void drawColumn(const void* columnPtr, ImVec2 pos, ImVec2 size, float switchHeight);

    /// @brief Format @p id's current value for display.
    void valueText(odyssey::Param id, char* out, std::size_t n) const;

    Transport& transport;
    OdysseyLink& link;
    SynthPlayer& player;
    SynthPatches& patches;
    Seq1601& seq;

    Page page = Page::roll;
    int voice = 0;                  ///< which odyssey voice is being edited
    int stepPage = 0;               ///< which block of 16 steps the roll shows
    int topPitch = 72;              ///< pitch at the top row of the roll
    int newLength = 1;              ///< length in steps for a note added by a tap
    int newVelocity = 100;          ///< velocity for a note added by a tap

    /// @brief Drawing a pitch line rather than tapping notes in.
    bool drawMode = false;
    /// @brief Snap a drawn line to semitones. Off, it keeps what was drawn, which is
    /// between the notes - the roll stores that even though the board cannot play it yet.
    bool drawSnap = true;
    /// @brief Let a drawn line sit on top of what is already there, so two lines sound
    /// together and the voice's duophony splits them across the oscillators.
    bool drawDuo = false;
    /// @brief Show the whole roll rather than one page, so a line can be drawn across
    /// every pattern in one go.
    bool spanAll = false;

    bool drawing = false;           ///< a line is being drawn right now
    int drawFirst = 0;              ///< the step it started on
    std::vector<float> drawPitch;   ///< what has been drawn, one pitch per step

    std::vector<int> scratch;       ///< reused by the roll drawing
    /// Whether the preset picker is showing.
    bool presetPickerOpen = false;
};
