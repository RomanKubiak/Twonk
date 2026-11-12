#pragma once

#include "OdysseyLink.hpp"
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
    SynthView(Transport& transport, OdysseyLink& link, SynthPlayer& player);

    const char* name() const override { return "SYNTH"; }

    /// @brief Show a tab: 0 roll, then vco, mix, filt, env, mod, out.
    void setPage(int index);

    void draw(ImVec2 pos, ImVec2 size) override;

private:
    /// @brief Which editor page is showing.
    enum class Page { roll, vco, mix, filter, env, mod, out };
    static constexpr int pageCount = 7;

    void drawHeader(ImVec2 pos, ImVec2 size);
    void drawFooter(ImVec2 pos, ImVec2 size);
    void drawRoll(ImVec2 pos, ImVec2 size);
    void drawParamPage(ImVec2 pos, ImVec2 size);

    /// @brief Draw one parameter's control, and send it if it changed.
    /// @param id the parameter.
    /// @param labelOverride a caption for this page, or nullptr for the parameter's own.
    /// @param pos top-left of the cell.
    /// @param size cell size.
    void paramCell(odyssey::Param id, const char* labelOverride, ImVec2 pos, ImVec2 size);

    /// @brief The stored wire value for @p id on the current voice (globals are shared).
    std::uint16_t& slot(odyssey::Param id);

    /// @brief Send every parameter of every voice, and the globals.
    void pushEverything();

    /// @brief Format @p id's current value for display.
    void valueText(odyssey::Param id, char* out, std::size_t n) const;

    Transport& transport;
    OdysseyLink& link;
    SynthPlayer& player;

    Page page = Page::roll;
    int voice = 0;                  ///< which odyssey voice is being edited
    int stepPage = 0;               ///< which block of 16 steps the roll shows
    int topPitch = 72;              ///< pitch at the top row of the roll
    int newLength = 1;              ///< length in steps for a note added by a tap
    int newVelocity = 100;          ///< velocity for a note added by a tap
    bool pushed = false;            ///< whether the patches have been sent to this board

    /// Wire values per voice, indexed by position in @ref odyssey::paramInfoTable.
    std::array<std::array<std::uint16_t, odyssey::paramInfoCount>, SynthPlayer::voiceCount> voiceRaw{};
    /// Wire values for the global parameters, which all voices share.
    std::array<std::uint16_t, odyssey::paramInfoCount> globalRaw{};

    std::vector<int> scratch;       ///< reused by the roll drawing
};
