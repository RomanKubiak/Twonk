#pragma once

#include "PartialsPanel.hpp"
#include "SwarmatronPanel.hpp"
#include "View.hpp"

#include <string>

class Engine;
class Parameter;
class Parameters;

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
    DroneView(Engine& engine, Parameters& params);

    const char* name() const override { return "DRONE"; }
    const char* alias() const override { return "drone"; }
    TabColours tabColours() const override { return {{IM_COL32(80, 120, 110, 255), IM_COL32(140, 110, 80, 255)}, 2}; }
    void draw(ImVec2 pos, ImVec2 size) override;
    LiveTarget liveTarget() const override;   ///< @brief The drone, the SWARM or PARTIALS, as shown.

private:
    Parameter* p(const std::string& suffix) const;   ///< "drone.<shown>.<suffix>"
    /// @brief An option parameter as a "- name +" list.
    void choice(const char* id, const std::string& suffix, const char* title, ImVec2 pos, float width, float height);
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
    int shown = 0;   ///< 0: the grain drone; Engine::droneCount: the SWARM; one past it: PARTIALS
};
