#pragma once

#include "UI/View.hpp"

#include <string>
#include <utility>
#include <vector>

/// @file CoreModView.hpp
/// @brief The MOD page: the core's LFOs, envelopes and their routes.

class Engine;
class Parameters;
class Parameter;
class Transport;
class CellRack;

/// @brief The MOD page: the core's own LFOs and envelopes, and the routes taking them to the
///        effects' values.
///
/// On the left the eight sources, each with what it is doing now; in the middle the one picked
/// - an LFO's cycle drawn with where it is in it, its shape, rate (or note value, synced),
/// phase and width; an envelope drawn over time, stage by stage with their curves, and a column
/// of controls for each stage - and underneath, the routes: a source, an effect slot (any insert
/// with an effect in it), one of its values, and how deep. Everything is a "mod.*" parameter,
/// so it lives in the session. The small screen's MOD page (control routes) is apart from this.
class CoreModView : public View {
public:
    /// @brief Over the engine (what the sources do now), the registry and the transport (none owned).
    CoreModView(Engine& engine, Parameters& params, Transport& transport) : engine(engine), params(params), transport(transport) {}

    const char* name() const override { return "MOD"; }
    const char* alias() const override { return "mods"; }
    TabColours tabColours() const override { return {{IM_COL32(150, 110, 200, 255), IM_COL32(110, 170, 200, 255)}, 2}; }
    void draw(ImVec2 pos, ImVec2 size) override;
    void setCells(CellRack* rack) { cells = rack; }   ///< @brief The cells, for their values' names (not owned).

private:
    void drawSources(ImVec2 pos, ImVec2 size);
    void drawLfo(int index, ImVec2 pos, ImVec2 size);
    void drawEnv(int index, ImVec2 pos, ImVec2 size);
    void drawRoutes(ImVec2 pos, ImVec2 size);
    Parameter* p(const std::string& id) const;
    /// @brief A knob on parameter @p id, its value shown as @p text.
    void knob(const char* id, const std::string& param, const char* label, const std::string& text, ImVec2 pos, ImVec2 size);
    /// @brief A lit button toggling boolean parameter @p param.
    void toggle(const char* id, const std::string& param, const char* label, ImVec2 pos, ImVec2 size);
    /// @brief The effect slots a route can reach now: every insert with an effect in it.
    struct Target {
        int slot;
        std::string label;
        int type;
    };
    std::vector<Target> targets() const;

    Engine& engine;
    Parameters& params;
    Transport& transport;
    int selected = 0;   ///< 0-3 LFO, 4-7 ENV
    CellRack* cells = nullptr;
};
