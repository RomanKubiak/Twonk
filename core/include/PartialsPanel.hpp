#pragma once

#include "imgui.h"
#include "Widgets/Keyboard.hpp"

#include <array>
#include <string>

class Engine;
class Parameter;
class Parameters;

/// @brief PARTIALS on the DRONE page: the spectrum as it sounds (a bar a partial, coloured by
///        the pitch class it falls on), the same partials as the Zero will draw them (a polygon
///        each on a spiral - its sides from its number, its size from its level, its turn from
///        its frequency, its colour from its pitch class), the knobs in three groups (SPECTRUM,
///        MOTION, ENVELOPE) and two octaves of keys to play it - HOLD keeps a chord sounding.
class PartialsPanel {
public:
    PartialsPanel(Engine& engine, Parameters& params) : engine(engine), params(params) {}
    void draw(ImVec2 pos, ImVec2 size);

    /// @brief A partial's hue (0..1) from the pitch class its frequency falls on: C red, round
    ///        the wheel to B. The Zero uses the same.
    static float hueOf(float hz);

private:
    Parameter* p(const std::string& key) const;
    void drawSpectrum(ImVec2 pos, ImVec2 size);
    void drawShapes(ImVec2 pos, ImVec2 size);
    void drawKeys(ImVec2 pos, ImVec2 size);
    void knobRow(const char* title, const int* knobs, int count, ImVec2 pos, ImVec2 size);

    Engine& engine;
    Parameters& params;
    int octave = 3;            ///< the keys' lowest C: C3
    bool hold = false;         ///< HOLD: a key tapped stays on until tapped again
    int pressed = -1;          ///< the key held under the finger (not HOLD)
    widgets::Keyboard keys;    ///< its range
    std::array<bool, 128> latched{};
    double clock = 0.0;        ///< the shapes' animation
    bool demoDone = false;     ///< GROOVECAN_PARTIALS_DEMO played its chord
};
