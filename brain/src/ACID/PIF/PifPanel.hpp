#pragma once

#include "CELLS/SynthCell.hpp"
#include "imgui.h"
#include "UI/Widgets/Keyboard.hpp"

#include <functional>
#include <string>

class Engine;
class Parameter;
class Parameters;

/// @file PifPanel.hpp
/// @brief The PIF's and the Laika's faces.

/// @brief The PIF's and the Laika's faces, after the PIF's photographs (Pif-large.jpg,
///        Pif_CCCP_keyboard.jpg), and the step sequencer under either.
///
/// The PIF: the metal top with the red power key and the white ones down its left, the dog at his
/// piano, the lettering and the speaker's holes; under it the two knobs and the 24 keys. The
/// Laika: the same case, wider, the dog on it Laika in her space helmet, and the Odyssey's
/// sections of sliders between her and the keys.
class PifPanel {
public:
    /// @brief Over the engine that plays it and the parameters its knobs are (neither owned). @p index: which
    ///        of the PIFs, and of the Laikas, from 0.
    PifPanel(Engine& engine, Parameters& params, int index) : engine(engine), params(params), index(index) {}
    /// @brief The face of the PIF, or of the Laika (@p laika), with its keys or (@p seq) its sequencer.
    void draw(ImVec2 pos, ImVec2 size, bool laika, bool seq);
    /// @brief The font to write Cyrillic with: the current one, else one that can; nullptr: none.
    static ImFont* cyrillic();

    static constexpr float seqWidth = 2000.0f, seqHeight = 520.0f;   ///< the sequencer's layout space

private:
    /// @brief One of the two as the panel needs it: its parameters' prefix and its controls' names.
    struct Voice {
        std::string prefix;   ///< "pif.1."
        std::function<const char*(int)> key;
        std::function<int(int)> positions;
        std::function<const char*(int, int)> positionName;
    };
    void pifFace(bool keysShown);
    void laikaFace(bool keysShown);
    template <class S> void drawSequencer(SynthCell<S>& synth, ImVec2 pos, ImVec2 size);

    void fit(ImVec2 pos, ImVec2 size, float w, float h);
    Parameter* p(int control) const;
    ImVec2 at(float x, float y) const { return ImVec2(origin.x + x * scale, origin.y + y * scale); }
    float px(float v) const { return v * scale; }
    void text(float x, float y, const char* s, float size, bool centred = true, ImU32 colour = 0, ImFont* font = nullptr);
    void logo(float x, float y, const char* s, float size);   ///< the outlined lettering
    void grille(float x, float y, int columns, float gap);
    void pifDog(float x, float y, float s);
    void laikaDog(float x, float y, float s);
    void piano(float x, float y, float s);
    void knob(int control, float x, float y, float r, const char* label);
    void smallKnob(int control, float x, float y, float r);
    void slider(int control, float x, float y, float w, float h, const char* label, ImU32 stripe);
    void toggle(int control, float x, float y, float w, float h);          ///< a switch: a tap, its next position
    /// @brief One of the PIF's keys down its left: pushed in and lit while @p on. @return tapped.
    bool sideKey(const char* id, float x, float y, float w, float h, bool on, ImU32 colour);
    bool pad(const char* id, const char* label, float x, float y, float w, float h, bool lit, float size = 14.0f);
    void padColumn(int control, float x, float y, float w, float h, float gap);
    void keyboard(float x, float y, float w, float h);
    void power(float x, float y, float w, float h);

    Engine& engine;
    Parameters& params;
    int index;
    bool laika = false;
    Voice voice;
    ImVec2 origin{};
    float scale = 1.0f;
    ImDrawList* dl = nullptr;
    int heldKey[2] = {-1, -1};
    double jumpShown[2][16] = {};
    widgets::Keyboard pifKeys{48, 71, 14, 3};      ///< the PIF's own 24, C to B
    widgets::Keyboard laikaKeys{12, 127, 22, 2};   ///< the Odyssey's three octaves
};
