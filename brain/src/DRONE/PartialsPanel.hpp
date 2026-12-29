#pragma once

#include "imgui.h"
#include "ThermalPartials.hpp"
#include "UI/Widgets/Keyboard.hpp"

#include <array>
#include <cstdint>
#include <string>

class Engine;
class Parameter;
class Parameters;

/// @file PartialsPanel.hpp
/// @brief PARTIALS' panel on the DRONE page.

/// @brief PARTIALS on the DRONE page: the spectrum as it sounds (a bar a partial, coloured by
///        the pitch class it falls on), the same partials as the C2 will draw them (a polygon
///        each on a spiral - its sides from its number, its size from its level, its turn from
///        its frequency, its colour from its pitch class), the knobs in three groups (SPECTRUM,
///        MOTION, ENVELOPE) and two octaves of keys to play it - HOLD keeps a chord sounding.
class PartialsPanel {
public:
    /// @brief Over the engine that plays it and the parameters its knobs are (neither owned).
    PartialsPanel(Engine& engine, Parameters& params) : engine(engine), params(params) {}
    /// @brief Draw it over the whole of @p size at @p pos (screen pixels) and take its touches. Every frame it shows.
    void draw(ImVec2 pos, ImVec2 size);
    void setThermal(class QwiicDevices* q) { qwiic = q; }   ///< @brief The camera the levels can come from (not owned).

    /// @brief A partial's hue (0..1) from the pitch class its frequency falls on: C red, round
    ///        the wheel to B. The C2 uses the same.
    static float hueOf(float hz);

private:
    Parameter* p(const std::string& key) const;
    void drawSpectrum(ImVec2 pos, ImVec2 size);
    void drawShapes(ImVec2 pos, ImVec2 size);
    void drawKeys(ImVec2 pos, ImVec2 size);
    /// @brief The camera's picture large, each pixel with the partial it sets.
    void drawThermal(ImVec2 pos, ImVec2 size);
    void knobRow(const char* title, const int* knobs, int count, ImVec2 pos, ImVec2 size);

    Engine& engine;
    Parameters& params;
    bool hold = false;         ///< HOLD: a key tapped stays on until tapped again
    int pressed = -1;          ///< the key held under the finger (not HOLD)
    widgets::Keyboard keys{12, 127, 15, 3};   ///< C0 - G9, 15 white keys from C3
    std::array<bool, 128> latched{};
    class QwiicDevices* qwiic = nullptr;
    ThermalPartials::Picture picture{};
    std::uint64_t pictureSeen = 0;
    bool demoDone = false;     ///< TWONK_PARTIALS_DEMO played its chord
};
