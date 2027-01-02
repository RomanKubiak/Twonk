#pragma once

#include "Mangler.hpp"
#include "ACID/NeonSteps.hpp"
#include "CELLS/SynthCell.hpp"
#include "UI/Widgets/Keyboard.hpp"
#include "UI/Widgets/Neon.hpp"
#include "imgui.h"

#include <array>
#include <string>
#include <vector>

class Engine;
struct ManglerGroup;
class Parameter;
class Parameters;

/// @file ManglerPanel.hpp
/// @brief The MANGLER's face.

/// @brief The MANGLER's face: the formula in large letters over what it sounds like, its bytes laid out as a map, and the knobs.
///
/// A tap on the formula opens it: keys for it lie where the piano was, a computer's keyboard types into it, and what is a formula
/// plays as it is written. One that is not (yet) stays red, and the last one plays on.
class ManglerPanel {
public:
    /// @brief Over the engine that plays it and the parameters its knobs are (neither owned). @p index: which
    ///        of them, from 0.
    ManglerPanel(Engine& engine, Parameters& params, int index) : engine(engine), params(params), index(index) {}
    /// @brief Draw it and take its touches, fitted into @p size at @p pos (screen pixels) and centred. Every frame it shows.
    /// @p seq: its step sequencer under it in place of the keys.
    void draw(ImVec2 pos, ImVec2 size, bool seq);

private:
    Parameter* p(int control) const;
    int sw(int control) const;
    float value(int control) const;
    void lights();
    void face(float height, bool keysShown);
    void head();
    void formulaBar(float x, float y, float w, float h);
    void tube(float x, float y, float w, float h);    ///< the sound, and the formula's bytes behind it
    void map(float x, float y, float w, float h);     ///< the formula's bytes: 256 of t a column
    void knobs();
    void presetBar(float x, float y, float w, float h);
    void choosePreset(int k);
    void row(float y, const std::vector<ManglerGroup>& groups);
    void dial(int control, const char* label, float x, float y, float r, ImU32 colour, float room = 0.0f);
    void pick(int control, const char* label, float x, float y, float w, float h, ImU32 colour);
    void keyboard(float x, float y, float w, float h);

    void open();                                ///< start to write
    void close(bool keep);                      ///< done; @p keep: with it as written, else as it was
    void type(const std::string& letters);      ///< at the cursor
    void typed();                               ///< the computer's keyboard
    void writeKeys(float x, float y, float w, float h);
    void store(const std::string& formula);     ///< into the parameters

    Engine& engine;
    Parameters& params;
    int index;
    widgets::Neon ui;
    widgets::Keyboard keys{12, 127, 22, 2};
    int heldKey = -1;
    int preset = 0;                      ///< the one last chosen
    bool writing = false;
    std::string now, was, why;           ///< the formula; as it was before it was opened; what is wrong with it
    std::size_t cursor = 0;
    int wrongAt = 0;                     ///< the letter it goes wrong at, from 1, or 0
    float loud = 0.0f, hz = 0.0f;
    std::uint32_t t = 0;                 ///< the formula's
    std::vector<std::uint8_t> mapped;    ///< the map's bytes
    std::string mappedOf;                ///< and what they are of
    NeonSteps<Mangler> lower;            ///< its sequencer
};
