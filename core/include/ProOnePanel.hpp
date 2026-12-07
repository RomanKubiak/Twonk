#pragma once

#include "imgui.h"
#include "Widgets/Keyboard.hpp"

#include <string>

class Engine;
class Parameter;
class Parameters;

/// @brief One Pro-One's face, drawn as the instrument's panel (resources/Pro-one.jpg): the
///        walnut cheeks, the black plate and its white-ruled sections - MODULATION, OSCILLATOR A
///        and B, LFO/CLOCK, SEQUENCER, ARPEGGIATE, MODE, MIXER, GLIDE, FILTER, AMPLIFIER, MASTER
///        TUNE and VOLUME - with their numbered knobs and paddle switches where the photograph
///        has them. To the left the pitch and mod wheels; to the right a MODS section for the
///        tellun.com/proone mods (OSC A's triangle, the noise colour, the LFO inverted or as
///        sample & hold, resonance as a destination, the filter envelope inverted), the clock's
///        source, the power and what it plays.
///
/// Knobs turn by dragging up and down; a two-way switch flips on a tap, a three-way one moves
/// toward the half tapped. Everything is a "proone.N.*" parameter but the pitch wheel, which
/// springs back and goes straight to the synth.
class ProOnePanel {
public:
    ProOnePanel(Engine& engine, Parameters& params, int index) : engine(engine), params(params), index(index) {}
    void draw(ImVec2 pos, ImVec2 size);
    /// @brief The panel and, under it as wide as it, a keyboard playing it (C0 - G9, from the
    ///        Pro-One's own lowest C; < > move it). A MIDI controller playing it lights its keys.
    void drawWithKeys(ImVec2 pos, ImVec2 size);

    static constexpr float width = 2010.0f, height = 452.0f;   ///< the layout's space

private:
    Parameter* p(int control) const;
    ImVec2 at(float x, float y) const { return ImVec2(origin.x + x * scale, origin.y + y * scale); }
    float px(float v) const { return v * scale; }

    void text(float x, float y, const char* s, float size, bool centred = true, ImU32 colour = 0);
    void box(float x0, float y0, float x1, float y1, const char* title);
    void knob(int control, float x, float y, const char* label);
    void octave(int control, float x, float y, const char* label);
    /// @brief A paddle switch; @p names: print its position names beside it (left or right).
    void paddle(int control, float x, float y, const char* label, int namesSide = 0);
    void wheels();
    void mods();
    void readout(float x, float y);

    Engine& engine;
    Parameters& params;
    int index;
    ImVec2 origin{};
    float scale = 1.0f;
    ImDrawList* dl = nullptr;
    float bendHeld = 0.0f;
    bool bendTouched = false;   ///< the pitch wheel is held on the screen (else MIDI moves it)
    widgets::Keyboard keys{12, 127, 22, 3};   ///< from C3 (MIDI 48, the Pro-One's lowest key)
    int heldKey = -1;           ///< the on-screen key held (playing the synth)
};
