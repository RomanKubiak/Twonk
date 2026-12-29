#pragma once

#include "UI/Widgets/Keyboard.hpp"

#include "Tb303.hpp"
#include "Tb303Bank.hpp"
#include "UI/View.hpp"

#include <array>

class Parameters;
class Parameter;
class Transport;
class Tb303Bank;
struct Tb303Pattern;

/// @file Tb303View.hpp
/// @brief The four 303s on the screen.

/// @brief The 303 screen: four Open303 voices, each with its acid pattern, its knobs and the
/// Devil Fish / TD-3-MO mods.
///
/// On a wide screen all four are panels of their own in a 2 x 2 grid, each with its sequencer
/// built in, as the hardware has it. Each voice is one of three 303s - PURE (Roland's), DEVILFISH
/// or MODDEDOUT (Behringer's TD-3-MO) - with the same sequencer, that model's engine and its
/// panel, in a light or a dark colour. FOCUS, under the number of each, shows that one alone, enlarged to the
/// whole page. A narrow screen shows one voice at a time, on SEQ, CONTROLS and MODS pages.
///
/// The sequencer works the way the 303's pattern write does: pick a step, play its note on the
/// keyboard - which writes it, opens its gate and moves on to the next step - and set its
/// octave, accent and slide with the buttons beside. The playing step is lit from the
/// transport, which the sequencers start and stop with.
class Tb303View : public View {
public:
    /// @brief Construct over the parameters the voices keep and the transport they follow.
    Tb303View(Parameters& params, Transport& transport);

    const char* name() const override { return "303"; }
    /// @brief Silver, as the 303's panel.
    TabColours tabColours() const override { return {{IM_COL32(199, 202, 207, 255)}, 1}; }
    void draw(ImVec2 pos, ImVec2 size) override;
    /// @brief The voices' pattern banks, for the pattern keys and RANDOM (not owned).
    void setBank(Tb303Bank* patterns) { bank = patterns; }
    /// @brief Show every voice's STEPS (0) or RANDOM (1) view, as the launch options ask.
    void setSequencerView(int which) { view.fill(which == 1 ? 1 : 0); }
    /// @brief The voice a MIDI controller plays: the one last touched, or the one shown.
    int liveVoice() const { return played; }

private:
    static constexpr int voices = 4;

    void drawFocused(ImVec2 pos, ImVec2 size);   ///< @brief @ref focus alone, as large as fits, under a row to go to the others.
    /// @brief One voice as a whole panel: header, knobs, switches and its sequencer.
    void drawPanel(int v, ImVec2 pos, ImVec2 size);
    void drawSequencer(ImVec2 pos, ImVec2 size);   ///< @brief Steps, keyboard and step buttons of @ref voice.
    void drawControls(ImVec2 pos, ImVec2 size);    ///< @brief Narrow screen: the 303's knobs and the mix.
    void drawMods(ImVec2 pos, ImVec2 size);        ///< @brief Narrow screen: the mods' knobs and switches.
    /// @brief STEPS / RANDOM, the eight pattern keys, copy and paste, length and transpose.
    void drawPatternBar(ImVec2 pos, float width, float height);
    /// @brief The random pattern generator of @ref voice, as the abl3's page.
    void drawRandom(ImVec2 pos, ImVec2 size);
    /// @brief The voice's MIDI out: destination and channel.
    void drawMidiOut(ImVec2 pos, float height);
    /// @brief Write @p pattern into the voice's edited steps.
    void writePattern(const Tb303Pattern& pattern);
    /// @brief One knob of @ref voice, in its panel's style.
    /// @p label: another name than the knob's own; @p style: a widgets::KnobStyle, -1 the panel's.
    void knob(int param, ImVec2 pos, ImVec2 size, const char* label = nullptr, int style = -1);
    /// @brief A switch of @ref voice as a button that steps through its positions.
    void switchButton(int param, const char* label, ImVec2 pos, ImVec2 size);
    /// @brief The mix knobs of `voice`: "level" or "pan".
    void mixKnob(const char* which, ImVec2 pos, ImVec2 size);
    bool blackKnobs() const;   ///< @brief The voice's panel is the TD-3-MO's.
    int model() const;         ///< @brief The voice's Tb303::Model.

    /// @brief A parameter of the voice showing: "cutoff", "step.3.key", ...
    Parameter* param(const char* suffix) const;
    Parameter* stepParam(int step, const char* field) const;

    Parameters& params;
    Transport& transport;
    int voice = 0;                        ///< the voice being drawn (or shown, on a narrow screen)
    int played = 0;                       ///< see liveVoice()
    int focus = -1;                       ///< wide screen: the voice shown alone, -1: all four
    int page = 0;                         ///< narrow screen: 0 SEQ, 1 CONTROLS, 2 MODS
    std::array<int, voices> selected{};   ///< each voice's step being written
    std::array<widgets::Keyboard, voices> keys{};   ///< each voice's keyboard
    std::array<Tb303Bank::Live, voices> live{};   ///< each voice's APPLY, not kept in a session
    std::array<int, voices> view{};       ///< each voice's sequencer view: 0 STEPS, 1 RANDOM
    Tb303Bank* bank = nullptr;            ///< see setBank
    bool haveClip = false;                ///< a pattern has been copied
    std::array<Tb303::Step, 16> clipSteps{};   ///< ... and here it is
    int clipLength = 16;
};
