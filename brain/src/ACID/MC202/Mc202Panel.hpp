#pragma once

#include "imgui.h"
#include "UI/Widgets/Keyboard.hpp"

#include <string>

class Engine;
class Parameter;
class Parameters;

/// @file Mc202Panel.hpp
/// @brief The MC-202's face.

/// @brief The MC-202's face, after its photographs (resources/mc202*.jpg): the grey panel, the
///        synth's sliders (orange capped, the source mixer's green) and slide switches along the
///        top, the knobs, the logo and the LCD across the middle, and the MicroComposer's blue keys
///        and 32-key F - C keyboard below - with, where the unit has only its LCD, the channel's
///        notes drawn along a line (each as long as its step time, as high as its pitch, the one
///        playing lit, the cursor's ringed).
///
/// EDIT: a key writes the note at the cursor (or adds one at the end) and moves on; the STEP
/// keys set its step time, the GATE keys its gate (REST, STACC, NON LEG, LEGATO, TIE), ACC and
/// PORTA mark it; BACK / FWD move the cursor, DEL and INS take one out or copy it in. PLAY: the
/// keys play the synth. START / CONT-STOP run it when it is not following the transport.
class Mc202Panel {
public:
    /// @brief Over the engine that plays it and the parameters its knobs are (neither owned).
    Mc202Panel(Engine& engine, Parameters& params) : engine(engine), params(params) {}
    /// @brief Draw it and take its touches, fitted into @p size at @p pos (screen pixels) and centred. Every frame it shows.
    void draw(ImVec2 pos, ImVec2 size);

    static constexpr float width = 2000.0f, height = 1000.0f;   ///< the layout's space

private:
    Parameter* p(int control) const;
    ImVec2 at(float x, float y) const { return ImVec2(origin.x + x * scale, origin.y + y * scale); }
    float px(float v) const { return v * scale; }
    void text(float x, float y, const char* s, float size, bool centred = true, ImU32 colour = 0);
    void section(float x0, float x1, const char* title);
    void slider(int control, float x, float y0, float y1, bool green, const char* label);
    void slideSwitch(int control, float x, float y, float h, int side);
    void knob(int control, float x, float y, float r, const char* label, const char* low = nullptr, const char* high = nullptr);
    bool key(const char* id, const char* label, float x, float y, float w, float h, bool lit = false, bool white = false);
    void lcd(float x, float y, float w, float h);
    void timeline(float x, float y, float w, float h);
    void keyboard(float x, float y, float w, float h);
    void writeKey(int note);

    Engine& engine;
    Parameters& params;
    ImVec2 origin{};
    float scale = 1.0f;
    ImDrawList* dl = nullptr;
    int channel = 0;        ///< the channel being edited (CHANNEL)
    bool editMode = true;   ///< EDIT, else PLAY
    int cursor = 0;         ///< the note being edited
    int heldKey = -1;       ///< the on-screen key held (playing the synth)
    widgets::Keyboard keys{12, 127, 19, 2};   ///< C0 - G9, 19 white keys from C2
};
