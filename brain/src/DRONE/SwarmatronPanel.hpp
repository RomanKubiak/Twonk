#pragma once

#include "imgui.h"

#include <string>

class Engine;
class Parameter;
class Parameters;

/// @file SwarmatronPanel.hpp
/// @brief The SWARM's front panel on the DRONE page.

/// @brief The SWARM drone's face: the Swarmatron's front panel, drawn as the instrument is.
///
/// The walnut case, the teal crackle-finish plate, its controls where the Operator's Guide and
/// the photographs (1.jpg, the guide's page 2) have them - V, I, the eight voice
/// switches, T and its +/- ; C, X, R; F, Q, the big F/SW, N, D; A, D, S, R; the pilot light,
/// the power key, the pitch floor F and range R - and below, the two ribbons on their wooden
/// bases (pitch, then swarm), the eight tuning trims between them and the trigger switches A
/// and B. The voices' wave (saws or sines), which the original does not offer, is the W
/// toggle where later Swarmatrons have their FM switch.
///
/// The knobs turn by dragging up and down; the ribbons are played by pressing along them, each
/// by its own finger so the two can be pulled together ("taffy pull"). Everything is a
/// "drone.2.*" parameter but the ribbon's touch (the gate) and I, which go straight to the synth.
class SwarmatronPanel {
public:
    /// @brief Over the engine that plays it and the parameters its knobs are (neither owned).
    SwarmatronPanel(Engine& engine, Parameters& params) : engine(engine), params(params) {}
    /// @brief Draw it and take its touches, fitted into @p size at @p pos (screen pixels) and centred. Every frame it shows.
    void draw(ImVec2 pos, ImVec2 size);

private:
    Parameter* p(const std::string& suffix) const;   ///< "drone.2.<suffix>"
    ImVec2 at(float x, float y) const { return ImVec2(origin.x + x * scale, origin.y + y * scale); }
    float px(float v) const { return v * scale; }

    void drawCase();
    void drawPlate();
    void label(float x, float y, const char* text, float size = 26.0f);
    void screw(float x, float y);
    /// @brief A knob (its skirt radius @p r) turning parameter @p suffix; @p big: the F/SW knob.
    void knob(const char* suffix, float x, float y, float r, bool big = false);
    void toggle(const char* suffix, float x, float y);
    void voiceButton(int v, float x, float y);
    void roundButton(const char* suffix, float x, float y, const char* letter);
    void interruptButton(float x, float y);
    void latchButton(float x, float y);   ///< LATCH: the pitch ribbon plays on when let go
    void pilot(float x, float y);
    void powerKey(float x, float y);
    /// @brief A ribbon: its wooden base [x0, x1] x [y0, y1]; @p pitch: the pitch ribbon (it gates).
    void ribbon(float x0, float x1, float y0, float y1, bool pitch);
    void trims(float x0, float x1, float y);
    void trimsPanel();   ///< the trims as eight knobs, over the panel
    void pushButton(ImVec2 centre, float r, bool on);   ///< a voice or trigger switch: on raised and lit, off sunken
    void readout();
    bool trimsOpen = false;
    bool latch = false;   ///< the pitch ribbon's gate held open

    Engine& engine;
    Parameters& params;
    ImVec2 origin{};
    float scale = 1.0f;
    ImDrawList* dl = nullptr;
};
