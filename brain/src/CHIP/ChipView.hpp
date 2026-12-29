#pragma once

#include "UI/Widgets/Keyboard.hpp"

#include "ChipRack.hpp"
#include "UI/View.hpp"

#include <array>
#include <string>
#include <vector>

class Engine;
class Parameters;

/// @file ChipView.hpp
/// @brief The CHIP page: the slots, their patches, the editors.

/// @brief The CHIP page: eight slots of emulated sound chips.
///
/// Down the left, the slots, each with the chip it holds and a light while it sounds. On the
/// right, the selected slot: which chip, a preset, and its patch as knobs in the chip's own
/// boxes (the operators of an FM chip, the SID's filter ...), and a keyboard to play it.
/// A slot plays what a sequencer track sends to MIDI OUT "CHIP" on the slot's channel, what
/// the 1601 sends to "CHIP n", and its keys; each slot is a mixer strip of its own. Under the
/// slots, GAME SFX: the strip's game's sound effects, to edit and try.
class ChipView : public View {
public:
    /// @brief Over the engine, whose rack it shows, and the parameters (neither owned).
    ChipView(Engine& engine, Parameters& params) : engine(engine), params(params) {}

    const char* name() const override { return "CHIP"; }
    LiveTarget liveTarget() const override;   ///< @brief The selected slot.
    const char* alias() const override { return "chip"; }
    /// @brief The Commodore 64's rainbow: red, orange, yellow, green, blue, in stripes across.
    TabColours tabColours() const override
    {
        return {{IM_COL32(216, 38, 54, 255), IM_COL32(240, 122, 40, 255), IM_COL32(244, 200, 48, 255), IM_COL32(64, 170, 84, 255),
                 IM_COL32(56, 120, 196, 255)},
                5, true};
    }
    void draw(ImVec2 pos, ImVec2 size) override;
    /// @brief Fill the first slots with a chip each, for screenshots (--chip-demo).
    void demo();
    /// @brief Every frame, whichever page is shown: fills a pending demo.
    void frame() { if (demoPending) fillDemo(); }

private:
    void drawSlots(ImVec2 pos, ImVec2 size);
    void drawPatch(ImVec2 pos, ImVec2 size);
    void drawKeys(ImVec2 pos, ImVec2 size);
    /// @brief A whole machine's own panel: its display and its keys (the ESQ-1's).
    void drawPanel(chip::Chip& machine, const chip::Chip::PanelText& text, ImVec2 pos, ImVec2 size);
    /// @brief Put @p type in slot @p slot, its knobs at preset @p preset.
    void load(int slot, chip::Type type, int preset);
    void fillDemo();
    /// @brief The SID's editor, in the SidStation ASID's style (ChipEditors.cpp).
    void drawSid(ImVec4 area);
    /// @brief The CZ's editor: the CZ-101's panel and an envelope to draw (ChipEditors.cpp).
    void drawCz(ImVec4 area);
    /// @brief The ESQ-1 slot: its panel, an editor of its programs, its banks (ChipEsqEditor.cpp).
    void drawEsq(chip::Chip& machine, const chip::Chip::PanelText& text, ImVec4 area);
    /// @brief The strip's GAME's sounds: a knob for each control, a pad to try each (ChipGameSfx.cpp).
    void drawGameSfx(ImVec2 pos, ImVec2 size);
    void loadEsqBanks();                ///< @brief The patch collection's folders and banks, from roms/esq1/banks.
    int knob(int k) const;              ///< @brief Knob @p k of the shown slot.
    void setKnob(int k, int value);     ///< @brief Set knob @p k of the shown slot.

    Engine& engine;
    Parameters& params;
    int slot = 0;
    std::array<int, ChipRack::slots> preset{};
    int held = -1;             ///< the key the keyboard is holding down
    widgets::Keyboard keys{12, 127, 15, 4};   ///< C0 - G9, 15 white keys from C4
    bool demoPending = false;
    bool sfxShown = false;   ///< GAME SFX, under the slots, in place of a slot
    int sfxSound = 0;        ///< the sound it edits
    int sidTab = 0, sidVoice = 0;              ///< the SID editor's tab and voice
    int czLine = 0, czEnv = 2, czFocus = 3;    ///< the CZ editor's line, envelope, and what it shows (0 waves, 1/2 key follow, 3 envelope)
    float esqData = 1.0f, esqPitch = 0.5f, esqMod = 0.0f;   ///< the ESQ-1's slider and wheels
    int esqView = 0, esqEnv = 3, esqLfo = 0, esqFolder = 0;   ///< the ESQ-1 slot's view, and the editor's envelope and LFO
    struct EsqFolder {
        std::string name;
        std::vector<std::string> banks;   ///< paths of its .syx banks
    };
    std::vector<EsqFolder> esqFolders;
    bool esqBanksLoaded = false;
    std::string esqLoadedBank;  ///< --chip-demo: filled on the first frame, after the session is restored
};
