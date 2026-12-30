#pragma once

#include "ChipRack.hpp"
#include "POLY/PolySeqView.hpp"
#include "UI/View.hpp"
#include "UI/Widgets/DeviceTabs.hpp"
#include "UI/Widgets/Neon.hpp"

#include <array>
#include <string>
#include <vector>

class Engine;
class Parameter;
class Parameters;

/// @file ChipView.hpp
/// @brief The CHIP page: a tab for each chip there is, its panel, its keys and its sequencer.

/// @brief The CHIP page: emulated sound chips, a tab each, added and removed on demand.
///
/// Up to ChipRack::slots at once, any of them, the same one as often as wanted (the ESQ-1 once). Which chip is the parameter
/// "chip.N.type"; none is an empty slot, and an empty project has only those. Each has a mixer strip, a MIDI destination
/// (CHIP, the channel its slot), a sequencer target, and under its panel a keyboard or a step sequencer, as the synths of
/// the POLY page have. The panels are all neon: @ref drawFm the FM chips' (their operators, their envelopes, how they are
/// joined), @ref drawPlain the consoles' and home keyboards', @ref drawSpeech the talking ones' (their words as pads), and
/// the SID's, the CZ's and the ESQ-1's own. At the right end GAME SFX: the strip's game's sound effects, to edit and try.
class ChipView : public View {
public:
    /// @brief Over the engine, whose rack it shows, and the parameters (neither owned).
    ChipView(Engine& engine, Parameters& params);

    const char* name() const override { return "CHIP"; }
    LiveTarget liveTarget() const override;   ///< @brief The chip shown; nothing of its own when there is none.
    const char* alias() const override { return "chip"; }
    /// @brief The Commodore 64's rainbow: red, orange, yellow, green, blue, in stripes across.
    TabColours tabColours() const override
    {
        return {{IM_COL32(216, 38, 54, 255), IM_COL32(240, 122, 40, 255), IM_COL32(244, 200, 48, 255), IM_COL32(64, 170, 84, 255),
                 IM_COL32(56, 120, 196, 255)},
                5, true};
    }
    void draw(ImVec2 pos, ImVec2 size) override;
    void left() override { hands.release(); }
    /// @brief Fill the first slots with a chip each, for screenshots (--chip-demo).
    void demo();
    /// @brief Every frame, whichever page is shown: fills a pending demo.
    void frame() { if (demoPending) fillDemo(); }

private:
    int current() const;   ///< the slot shown, the first with a chip when that is empty; -1 none
    int add(chip::Type type);           ///< @brief @p type into the first empty slot. @return which, -1 none is.
    void remove(int s);                 ///< @brief Slot @p s emptied: all it was set to, its strip and its sequence as new.
    /// @brief Put @p type in slot @p slot, its knobs at preset @p preset.
    void load(int slot, chip::Type type, int preset);
    void fillDemo();
    void drawAdd(ImVec2 pos, ImVec2 size);      ///< @brief What can be added, a card each.
    void drawChip(ImVec2 pos, ImVec2 size);     ///< @brief The slot's chip: the line along the top, and its panel.
    void drawPresets(float top, float tall);

    // --- the panels, in units (ui): from @p top to @p tall, 2000 wide (ChipPanels.cpp) -----------------
    void drawFm(float top, float tall);
    void drawPlain(float top, float tall);
    void drawSpeech(float top, float tall);
    void drawNames(float top, float tall);      ///< @brief Every name of a knob that has many, to pick from.
    void drawSid(float top, float tall);        ///< @brief The three voices side by side, their wavetables, what moves (ChipEditors.cpp).
    void drawCz(float top, float tall);         ///< @brief The lines, their waves, an envelope to draw (ChipEditors.cpp).
    void drawDie(float x, float y, float w, float h, ImU32 c);   ///< @brief The chip itself: a pin lit for each voice that sounds.
    /// @brief Knob @p k of the shown slot in a place of its own: a knob, a switch, or a name to step through. @p name: in place
    ///        of its own.
    void cell(int k, float x, float y, float w, float h, ImU32 c, const char* name = nullptr);
    /// @brief The knobs @p ks in rows that fill the place.
    void cells(const std::vector<int>& ks, float x, float y, float w, float h, ImU32 c, float least = 92.0f);
    int find(const char* key) const;            ///< @brief The place of the knob called @p key, -1 none.

    // --- the ESQ-1, in pixels (ChipEditors.cpp, ChipEsqEditor.cpp) ---------------------------------------
    /// @brief A whole machine's own panel: its display and its keys (the ESQ-1's).
    void drawPanel(chip::Chip& machine, const chip::Chip::PanelText& text, ImVec2 pos, ImVec2 size);
    /// @brief The ESQ-1 slot: its panel, an editor of its programs, its banks.
    void drawEsq(chip::Chip& machine, const chip::Chip::PanelText& text, ImVec4 area);
    /// @brief The strip's GAME's sounds: a knob for each control, a pad to try each (ChipGameSfx.cpp).
    void drawGameSfx(ImVec2 pos, ImVec2 size);
    void loadEsqBanks();                ///< @brief The patch collection's folders and banks, from roms/esq1/banks.
    int knob(int k) const;              ///< @brief Knob @p k of the shown slot.
    void setKnob(int k, int value);     ///< @brief Set knob @p k of the shown slot.
    /// @brief Which preset the knobs of slot @p s stand at, the one last loaded first; -1 none.
    int standing(int s, chip::Type type) const;

    Engine& engine;
    Parameters& params;
    int slot = 0;
    std::array<int, ChipRack::slots> preset{};
    widgets::DeviceTabs tabs;
    PolySeqView hands;                    ///< what is under the chip: its keys, or its sequencer
    enum Lower { none, keys, sequencer };
    Lower lower = keys;
    bool full = false;                    ///< the sequencer has the page
    widgets::Neon ui;
    std::vector<bool> romThere;           ///< by type: looked at as ADD opens
    int picking = -1;                     ///< the knob whose names are shown, -2: the presets, -1 none
    bool demoPending = false;   ///< --chip-demo: filled on the first frame, after the session is restored
    bool sfxShown = false;   ///< GAME SFX in place of a chip
    int sfxSound = 0;        ///< the sound it edits
    int sidTab = 0, sidVoice = 0;              ///< the SID's page, and the voice whose wavetable it shows
    int czLine = 0, czEnv = 2;                 ///< the CZ's line and envelope shown
    float esqData = 1.0f, esqPitch = 0.5f, esqMod = 0.0f;   ///< the ESQ-1's slider and wheels
    int esqView = 0, esqEnv = 3, esqLfo = 0, esqFolder = 0;   ///< the ESQ-1 slot's view, and the editor's envelope and LFO
    struct EsqFolder {
        std::string name;
        std::vector<std::string> banks;   ///< paths of its .syx banks
    };
    std::vector<EsqFolder> esqFolders;
    bool esqBanksLoaded = false;
    std::string esqLoadedBank;
};

/// @brief What a chip is on the page: its colour, and a line on it for the list it is added from.
namespace chiplook {
ImU32 hue(chip::Type type);
const char* what(chip::Type type);
const std::vector<std::vector<int>>& presets(chip::Type type);   ///< @brief Every preset of a type as its knobs' values, worked out once.
}  // namespace chiplook
