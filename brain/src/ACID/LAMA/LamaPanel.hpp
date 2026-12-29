#pragma once

#include "Lama.hpp"
#include "CELLS/SynthCell.hpp"
#include "UI/Widgets/Keyboard.hpp"
#include "UI/Widgets/Neon.hpp"
#include "imgui.h"

#include <array>
#include <string>

class Engine;
class Parameter;
class Parameters;

/// @file LamaPanel.hpp
/// @brief The ACID LAMA's face.

/// @brief The ACID LAMA's face: a neon monk before a synthwave sun, his mouth, brows and halo moved by what he sings,
///        the pad that sings under a finger, the knobs; under them his keys or his sequencer.
///
/// Drawn after the idea of AudioNerdz's Delay Lama (a singing monk over a pad and a few knobs); the picture is our own.
class LamaPanel {
public:
    /// @brief Over the engine that plays it and the parameters its knobs are (neither owned). @p index: which
    ///        of them, from 0.
    LamaPanel(Engine& engine, Parameters& params, int index) : engine(engine), params(params), index(index) {}
    /// @brief Draw it and take its touches, fitted into @p size at @p pos (screen pixels) and centred. Every frame it shows.
    /// @p seq: his step sequencer under him in place of the keys.
    void draw(ImVec2 pos, ImVec2 size, bool seq);

private:
    Parameter* p(int control) const;
    int sw(int control) const;
    void face(float height, float wide, bool keysShown);
    void scene(float x, float y, float w, float h);
    void monk(float cx, float top, float s);
    bool blinked();   ///< whether the eyes are shut just now
    /// @brief What was drawn since vertex @p first, cut up as the glitch box cuts the sound.
    void shaken(int first, float cx, float top, float s);
    void pad(float x, float y, float w, float h);
    void presetBar(float x, float y, float w, float h);
    void knob(int control, float x, float y, float r, ImU32 colour, float room = 0.0f);
    void pick(int control, float x, float y, float w, float h, ImU32 colour);   ///< a switch: its name over it, a tap its next position
    void keyboard(float x, float y, float w, float h);
    void sequencer(ImVec2 pos, ImVec2 size);
    void choosePreset(int k);

    Engine& engine;
    Parameters& params;
    int index;
    widgets::Neon ui;
    widgets::Keyboard keys{12, 127, 22, 2};
    int heldKey = -1;
    bool padHeld = false;
    int preset = 0;                      ///< the one last chosen
    std::array<double, 16> jumped{};
    int painting = -1;                   ///< the sequencer's page whose bars are drawn over
    // what the picture shows, a little behind what is sung
    float vowel = 0.5f, pitch = 48.0f, level = 0.0f, open = 0.0f, third = 0.0f;
    int trick = 0;
    double blink = 0.0;
    std::array<double, 6> rings{};       ///< when each echo ring set out
    int nextRing = 0;
    bool wasGate = false;
};
