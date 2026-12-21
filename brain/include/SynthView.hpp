#pragma once

#include "OdysseyLink.hpp"
#include "Seq1601.hpp"
#include "SynthPatches.hpp"
#include "SynthPlayer.hpp"
#include "Transport.hpp"
#include "View.hpp"

#include <array>
#include <bitset>
#include <cstdint>
#include <vector>

class Parameters;
class Prefs;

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
    /// @brief Which screen of the bottom menu an instance is: the piano roll (ROLL), the step
    ///        sequencer and its routing (1601), or the board's patch pages (ODDY). The three
    ///        share the player, the patches and the sequencer; each keeps its own place.
    enum class Section { roll, seq, synth };

    /// @brief Construct the view.
    /// @param transport Play state, for stepping the roll.
    /// @param link      The board; may be disconnected.
    /// @param player    Holds the rolls and plays them.
    /// @param patches   The patches the Core holds for the board.
    /// @param seq       The step sequencer, which shares the screen with the roll.
    /// @param section   Which of the three screens this one is.
    SynthView(Transport& transport, OdysseyLink& link, SynthPlayer& player, SynthPatches& patches,
              Section section = Section::synth);

    const char* name() const override { return section == Section::roll ? "ROLL" : section == Section::seq ? "1601" : "ODDY"; }
    /// @brief What --view and the scripts call it.
    const char* alias() const override { return section == Section::roll ? "roll" : section == Section::seq ? "seq" : "synth"; }
    /// @brief The odyssey voice being edited; on the 1601, its first row's engine when it has one.
    LiveTarget liveTarget() const override;
    /// @brief Shades of brown: the board's, lighter for the sequencers that play it.
    TabColours tabColours() const override
    {
        return {{section == Section::synth ? IM_COL32(122, 80, 48, 255)
                 : section == Section::roll ? IM_COL32(166, 122, 84, 255) : IM_COL32(190, 156, 112, 255)}, 1};
    }

    /// @brief Show a tab: 0 roll, 1 seq, 2 route, 3 vco, ... 8 fx - if it is one of this screen's.
    void setPage(int index);
    /// @brief The parameters holding each voice's MIDI OUT, which ROLL and 1601 show (not owned).
    void setParams(Parameters* list) { params = list; }
    /// @brief Where the ODDY panel's look (light or dark) is kept between runs (not owned).
    void setPrefs(Prefs* store) { prefs = store; }
    /// @brief The roll's zoom: steps across (4 to 64, all of them), rows of pitch (12 to 36: one to three octaves).
    void setZoom(int steps, int rows);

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
    /// @brief Draw every module on one panel, in two rows as on the Odyssey, in its light or
    ///        dark look: what ODDY shows when the screen is wide enough for all of it.
    void drawFullPanel(ImVec2 pos, ImVec2 size);
    bool darkLook() const;   ///< @brief The panel's look: chosen, or else the app's theme.




    /// @brief Draw one column of a module.
    /// @param columnPtr the Column to draw, kept opaque so the layout tables stay in the .cpp.
    /// @param pos top-left of the column.
    /// @param size column size.
    /// @param switchHeight height reserved for the switch row, the same for every column of
    ///        a module so the sliders match and the captions line up.
    void drawColumn(const void* columnPtr, ImVec2 pos, ImVec2 size, float switchHeight);

    /// @brief Format @p id's current value for display.
    void valueText(odyssey::Param id, char* out, std::size_t n) const;

    int firstPage() const;   ///< @brief This screen's first page.
    int lastPage() const;    ///< @brief ... and its last.

    Section section;
    Parameters* params = nullptr;   ///< see setParams
    Prefs* prefs = nullptr;         ///< see setPrefs
    bool fullPanel = false;         ///< this frame shows the whole board on one panel
    Transport& transport;
    OdysseyLink& link;
    SynthPlayer& player;
    SynthPatches& patches;

    Page page = Page::roll;
    int voice = 0;                  ///< which odyssey voice is being edited
    int visibleSteps() const;       ///< @brief Steps across: the zoom's, or all when there are fewer.
    int viewSteps = 16;             ///< zoom: steps across, at most
    int viewRows = 36;              ///< zoom: rows of pitch, 12 an octave
    int firstShown = 0;             ///< the first step shown
    int topPitch = 84;              ///< pitch at the top row of the roll
    ImVec2 panned{0.0f, 0.0f};      ///< a drag across the roll, what is not yet a whole step or row
    std::bitset<128> livePitches;   ///< a controller's notes the last frame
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

    bool drawing = false;           ///< a line is being drawn right now
    int drawFirst = 0;              ///< the step it started on
    std::vector<float> drawPitch;   ///< what has been drawn, one pitch per step

    std::vector<int> scratch;       ///< reused by the roll drawing
    /// Whether the preset picker is showing.
    bool presetPickerOpen = false;
};
