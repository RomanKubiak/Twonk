#pragma once

#include "imgui.h"
#include "UI/Widgets/Keyboard.hpp"

class Engine;
class Parameter;
class Parameters;

/// @file WaspPanel.hpp
/// @brief The Wasp's face, with its keys or its step sequencer.

/// @brief The Wasp's face, after its photograph: the black top with the speaker
///        grille and the yellow-ruled WASP plate with its sockets, the yellow-ruled panel below in
///        its sections - KEYBOARD, OSCILLATORS, CONTROL OSC., FILTER (the dashed CONTROL box under
///        it), ENVELOPE GENERATORS (VCA ENV over CONTROL ENV), OUTPUT - with its yellow knobs, and
///        the flat yellow and black touch keyboard, two octaves C to C.
///
/// The rotary switches (FT, the waveshapes, the filter's LO / BAND / HI) step between their
/// printed positions; SUSTAIN LEVEL and DELAY click into REPEAT fully anticlockwise, as the unit's
/// do. < > beside the keyboard move it an octave at a time (the unit plays its two from C2).
class WaspPanel {
public:
    /// @brief Over the engine that plays it and the parameters its knobs are (neither owned). @p index: which
    ///        of them, from 0.
    WaspPanel(Engine& engine, Parameters& params, int index) : engine(engine), params(params), index(index) {}
    /// @brief Draw it and take its touches, fitted into @p size at @p pos (screen pixels) and centred. Every frame it shows.
    void draw(ImVec2 pos, ImVec2 size);
    /// @brief The panel and, under it in place of the keys, the step sequencer (see StepSeq).
    void drawWithSequencer(ImVec2 pos, ImVec2 size);
    /// @brief The step sequencer alone in the Wasp's colours, in its own 2000 x 520 space: 16
    ///        steps (a light, a yellow knob, SKIP / OFF / ON and STOP / CONT / JUMP as touch pads,
    ///        as the Wasp's keys are), over the pages, CLOCK, PITCH, PLAY and RUN.
    void drawSequencer(ImVec2 pos, ImVec2 size);

    static constexpr float width = 2000.0f, height = 1000.0f;   ///< the layout's space
    static constexpr float seqHeight = 520.0f;                  ///< the sequencer's, as wide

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
    void top();     ///< the grille, the plate, the sockets, the power
    void panel();   ///< the yellow-ruled panel and its knobs
    /// @brief A flat touch pad (the Wasp's keys are): yellow when @p lit. @return tapped.
    bool pad(const char* id, const char* label, float x, float y, float w, float h, bool lit, float size = 14.0f);
    /// @brief A switch as a column of pads, one a position, top first.
    void padColumn(int control, float x, float y, float w, float h, float gap);

    Engine& engine;
    Parameters& params;
    int index;
    ImVec2 origin{};
    float scale = 1.0f;
    ImDrawList* dl = nullptr;
    int heldKey = -1;    ///< the on-screen key held
    double jumpShown[16] = {};   ///< until when a step's JUMP pad shows pressed
    widgets::Keyboard keys{12, 127, 15, 2};   ///< C0 - G9, 15 white keys from C2 (as the unit's)
};
