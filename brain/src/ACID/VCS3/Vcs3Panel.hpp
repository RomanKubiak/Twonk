#pragma once

#include "Vcs3.hpp"
#include "ACID/NeonSteps.hpp"
#include "CELLS/SynthCell.hpp"
#include "UI/Widgets/Keyboard.hpp"
#include "UI/Widgets/Neon.hpp"
#include "imgui.h"

#include <array>
#include <string>

class Engine;
class Parameter;
class Parameters;

/// @file Vcs3Panel.hpp
/// @brief The VCS3's face.

/// @brief The VCS3's face: the cabinet folded flat, its upright panel at the left and its desk at the right, in neon.
///
/// Everything is where the instrument of 1969 has it, row by row, with its numbers and letters: a number is the row a knob
/// feeds, a letter the column that reaches it. On the board the signals are seen: a row glows as loud as it is, and goes
/// on from each of its pins up the column.
class Vcs3Panel {
public:
    /// @brief Over the engine that plays it and the parameters its knobs are (neither owned). @p index: which
    ///        of them, from 0.
    Vcs3Panel(Engine& engine, Parameters& params, int index) : engine(engine), params(params), index(index) {}
    /// @brief Draw it and take its touches, fitted into @p size at @p pos (screen pixels) and centred. Every frame it shows.
    /// @p seq: its step sequencer under it in place of the keys.
    void draw(ImVec2 pos, ImVec2 size, bool seq);

private:
    /// @brief The little drawings by the knobs.
    enum class Wave { none, sine, ramp, square, triangle };
    Parameter* p(int control) const;
    int sw(int control) const;
    float value(int control) const;
    void lights();
    void face(float height, bool keysShown);
    void cabinet(float height);
    void head();       ///< the strip along the top: name, sounds, switches
    void upright();    ///< the panel that stands
    void desk();       ///< the one that lies before it
    void board(float x, float y, float cellW, float cellH);
    void stick(float x, float y, float w, float h);
    void meter(float x, float y, float w, float h);
    void presetBar(float x, float y, float w, float h);
    void choosePreset(int k);
    /// @brief A bar with a section's name on it, and the letter of the column that feeds it (0: none).
    void title(const char* name, float x, float y, float w, char letter = 0);
    void knob(int control, const char* label, float x, float y, float r, ImU32 colour, float room, Wave wave = Wave::none);
    void dial(int control, const char* label, char letter, float x, float y, float r, float room);
    void tag(const std::string& text, float x, float y, bool round, float lit);   ///< a number in a square, or a letter in a disc
    void wave(Wave kind, float shape, float x, float y, float w, float h, ImU32 colour);
    void pick(int control, const char* label, float x, float y, float w, float h, ImU32 colour);
    void toggle(int control, const char* label, float x, float y, ImU32 colour);
    void keyboard(float x, float y, float w, float h);

    Engine& engine;
    Parameters& params;
    int index;
    widgets::Neon ui;
    widgets::Keyboard keys{12, 127, 22, 2};
    int heldKey = -1;
    int preset = 0;                      ///< the one last chosen
    int pinInHand = Vcs3::white;         ///< the kind taken from the pins' tray
    int fromRow = -1, fromColumn = -1;   ///< the hole a finger went down on
    bool pressed = false;                ///< the red button
    NeonSteps<Vcs3> lower;               ///< its sequencer
    std::array<float, Vcs3::lights> lamp{};   ///< what the cell shows, a little behind it
    std::array<float, Vcs3::rows> glow{};     ///< the rows' lights, 0..1
    float needle = 0.0f, loud = 0.0f;
};
