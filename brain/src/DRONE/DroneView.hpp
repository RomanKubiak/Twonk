#pragma once

#include "PartialsPanel.hpp"
#include "SwarmatronPanel.hpp"
#include "ThermalPartials.hpp"
#include "UI/View.hpp"

#include <cstdint>
#include <functional>

#include <string>

class Engine;
class Parameter;
class Parameters;

/// @file DroneView.hpp
/// @brief The DRONE page.

/// @brief The DRONE page: the grain / wavetable drone, the SWARM (a Swarmatron, drawn as its
///        front panel by @ref SwarmatronPanel) and PARTIALS (the additive synth, @ref PartialsPanel).
///
/// Across the top what the drone is (on, GRAIN or WAVETABLE, its source - a built-in table or
/// any loop in the LOOP page's racks - the chord, how it scans); in the middle the source drawn
/// with where the scan is, the stretch SCATTER spreads the grains over and the grains sounding,
/// or, as a wavetable, its frames with the one playing; underneath, its sixteen values as knobs
/// (each one also a MOD page route's target). Everything is a "drone.N.*" parameter.
class DroneView : public View {
public:
    /// @brief Over the engine and the parameters (neither owned).
    DroneView(Engine& engine, Parameters& params);

    const char* name() const override { return "DRONE"; }
    const char* alias() const override { return "drone"; }
    TabColours tabColours() const override { return {{IM_COL32(80, 120, 110, 255), IM_COL32(140, 110, 80, 255)}, 2}; }
    void draw(ImVec2 pos, ImVec2 size) override;
    /// @brief The thermal camera, shown small at the top right while it is there (not owned).
    /// @param q The devices the camera is among, or null.
    /// @param turned The picture was tapped: how it is turned now, to be kept.
    void setThermal(class QwiicDevices* q, std::function<void(int)> turned);
    LiveTarget liveTarget() const override;   ///< @brief The drone, the SWARM or PARTIALS, as shown.

private:
    Parameter* p(const std::string& suffix) const;   ///< "drone.<shown>.<suffix>"
    /// @brief An option parameter as a "- name +" list.
    void choice(const char* id, const std::string& suffix, const char* title, ImVec2 pos, float width, float height);
    /// @brief The camera's picture, its right edge at @p right; a tap turns it. Left out where it
    ///        would come over the controls, which end at @p from.
    void drawThermal(float from, float right, float top, float side);
    void drawSource(ImVec2 pos, ImVec2 size);
    void drawKnobs(ImVec2 pos, ImVec2 size);
    /// @brief The source's picture as a touch surface: one finger dragged across moves POSITION
    ///        and up or down sets SIZE (a tap puts the scan where it lands); two pinched widen or
    ///        narrow SCATTER (the wheel too).
    void gestures(const ImVec4& area);
    bool pinching = false, moved = false;
    float pinchFrom = 1.0f, scatterFrom = 0.0f, dragFrom = 0.0f, sizeFrom = 0.0f;
    ImVec2 pressAt{};

    Engine& engine;
    Parameters& params;
    SwarmatronPanel swarmPanel;
    PartialsPanel partialsPanel;
    class QwiicDevices* qwiic = nullptr;
    std::function<void(int)> thermalTurned;
    ThermalPartials::Picture thermalShown{};
    std::uint64_t thermalSeen = 0;
    int shown = 0;   ///< 0: the grain drone; Engine::droneCount: the SWARM; one past it: PARTIALS
};
