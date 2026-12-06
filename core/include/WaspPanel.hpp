#pragma once

#include "imgui.h"
#include "Widgets/Keyboard.hpp"

class Engine;
class Parameter;
class Parameters;

/// @brief The Wasp's face, after its photograph (resources/wasp/): the black top with the speaker
///        grille and the yellow-ruled WASP plate with its sockets, the yellow-ruled panel below in
///        its sections - KEYBOARD, OSCILLATORS, CONTROL OSC., FILTER (the dashed CONTROL box under
///        it), ENVELOPE GENERATORS (VCA ENV over CONTROL ENV), OUTPUT - with its yellow knobs, and
///        the flat yellow and black touch keyboard, two octaves C to C.
///
/// The rotary switches (FT, the waveshapes, the filter's LO / BAND / HI) step between their
/// printed positions; SUSTAIN LEVEL and DELAY click into REPEAT fully anticlockwise, as the unit's
/// do. OCT moves the keyboard by an octave either way (the unit plays its two from C2).
class WaspPanel {
public:
    WaspPanel(Engine& engine, Parameters& params) : engine(engine), params(params) {}
    void draw(ImVec2 pos, ImVec2 size);

    static constexpr float width = 2000.0f, height = 1000.0f;   ///< the layout's space

private:
    Parameter* p(int control) const;
    ImVec2 at(float x, float y) const { return ImVec2(origin.x + x * scale, origin.y + y * scale); }
    float px(float v) const { return v * scale; }
    void text(float x, float y, const char* s, float size, bool centred = true);
    void knob(int control, float x, float y, float r, const char* label, const char* low = nullptr, const char* high = nullptr);
    void rotary(int control, float x, float y, float r, const char* label);
    bool button(const char* id, const char* label, float x, float y, float w, float h, bool lit);
    void keyboard(float x, float y, float w, float h);
    void dashed(float x0, float y0, float x1, float y1);

    Engine& engine;
    Parameters& params;
    ImVec2 origin{};
    float scale = 1.0f;
    ImDrawList* dl = nullptr;
    int octave = 0;      ///< the keyboard's shift, -1..1
    int heldKey = -1;    ///< the on-screen key held
    widgets::Keyboard keys;   ///< its range
};
