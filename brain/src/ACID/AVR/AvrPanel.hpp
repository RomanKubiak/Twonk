#pragma once

#include "Avr.hpp"
#include "ACID/NeonSteps.hpp"
#include "CELLS/SynthCell.hpp"
#include "UI/Widgets/Keyboard.hpp"
#include "UI/Widgets/Neon.hpp"
#include "imgui.h"

#include <array>
#include <string>
#include <vector>

class Engine;
struct AvrGroup;
class Parameter;
class Parameters;

/// @file AvrPanel.hpp
/// @brief The AVR's face.

/// @brief The AVR's face: the chip with its legs, lit as its pins are and to be tapped; its RAM in the window of its lid; what comes out;
///        what it says on its serial port; and the knobs, named as the program uses them.
class AvrPanel {
public:
    /// @brief Over the engine that plays it and the parameters its knobs are (neither owned). @p index: which
    ///        of them, from 0.
    AvrPanel(Engine& engine, Parameters& params, int index);
    /// @brief Draw it and take its touches, fitted into @p size at @p pos (screen pixels) and centred. Every frame it shows.
    /// @p seq: its step sequencer under it in place of the keys.
    void draw(ImVec2 pos, ImVec2 size, bool seq);

private:
    Parameter* p(int control) const;
    int sw(int control) const;
    float value(int control) const;
    const Avr::View* view() const;
    std::string programName(int position) const;      ///< empty: there is none
    void lights();
    void face(float height, bool keysShown);
    void head();
    void board(float x, float y, float w, float h);   ///< the chip
    void leg(int pin, const char* name, float x, float y, float w, float h, bool top);
    void tube(float x, float y, float w, float h);    ///< the sound
    void monitor(float x, float y, float w, float h); ///< the serial port
    void knobs();
    void shelf(float x, float y, float w, float h);   ///< the programs to choose from
    void presetBar(float x, float y, float w, float h);
    void choosePreset(int k);
    void row(float y, const std::vector<AvrGroup>& groups);
    void dial(int control, const char* label, float x, float y, float r, ImU32 colour, float room = 0.0f);
    void pick(int control, const char* label, float x, float y, float w, float h, ImU32 colour);
    void keyboard(float x, float y, float w, float h);

    Engine& engine;
    Parameters& params;
    int index;
    widgets::Neon ui;
    widgets::Keyboard keys{12, 127, 22, 2};
    int heldKey = -1;
    int preset = 0;                      ///< the one last chosen
    bool choosing = false;               ///< the programs lie over the chip
    float loud = 0.0f;
    std::array<std::uint8_t, 2048> ramWas{};
    std::array<float, 2048> warm{};      ///< a byte of the RAM glows when it has changed
    NeonSteps<Avr> lower;                ///< its sequencer
};
