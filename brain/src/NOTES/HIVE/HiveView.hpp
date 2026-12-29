#pragma once

#include "HivePlayer.hpp"
#include "NOTES/KeyTrigger.hpp"
#include "UI/View.hpp"

#include <array>
#include <string>

class Engine;
class Parameter;
class Parameters;
class Transport;

/// @file HiveView.hpp
/// @brief The HIVE page.

/// @brief The HIVE page: rhythm generators on octagons.
///
/// Up to eight octagons, placed by tapping the grid beside the hive; each one a generator -
/// EUCLID, METRIC (weight), INDISP (Barlow's indispensability), BITWISE or MODULO - played on
/// a sampler track, a drum synth voice or any synth engine the 1601 can play. The hive's
/// outline sets the step count (one step a side; LENGTH shortens or lengthens it), every
/// octagon runs it in time with the transport, and one touching others can take their
/// pattern in with AND, OR, XOR or NOT. Each octagon is clocked with the hive, at a division of
/// its own locked to the transport (SYNC, 1/1 to 1/64T), or FREE at a tempo of its own. The
/// playing step lights its side of the outline and each octagon's own step its dot in its ring.
/// HIVE N's settings are "hive.N.*" parameters.
class HiveView : public View {
public:
    /// @brief The page of HIVE @p number (from 1). Nothing is owned: @p settings are its parameters, @p player is the
    ///        HIVE as it plays, for the lights.
    HiveView(Engine& engine, Parameters& params, const Transport& transport, int number, const HivePlayer::Settings& settings, const Keyed<HivePlayer>& player)
        : engine(engine), params(params), transport(transport), number(number), settings(settings), player(player) {}

    const char* name() const override { return "HIVE"; }
    const char* alias() const override { return "hive"; }
    TabColours tabColours() const override { return {{IM_COL32(200, 150, 60, 255), IM_COL32(60, 170, 160, 255)}, 2}; }
    void draw(ImVec2 pos, ImVec2 size) override;

    /// @brief HIVE @p number's parameters added (again); where they are.
    static HivePlayer::Settings registerParameters(Parameters& params, int number);
    static std::string prefix(int number);   ///< @brief "hive.2."
    /// @brief The targets: OFF, SAMPLER 1-16, DRUM 1-16, then the 1601's engines.
    static int targetCount();
    /// @brief "OFF", "SAMPLER 3", "DRUM 7", or the engine's name (Seq1601::targetName).
    static std::string targetName(int target);
    /// @brief What a target is: nothing, a sampler slot, a drum voice, or an engine of the 1601's list.
    enum TargetKind { none, sampler, drum, synth };
    /// @brief What @p target is, and its sampler slot, drum voice or Seq1601::Target in @p index.
    static TargetKind targetKind(int target, int& index);

private:
    Parameter* p(int octagon, const char* suffix) const;
    void drawHive(ImVec2 pos, ImVec2 size, const HiveState& hv, int step);
    void drawPanel(ImVec2 pos, ImVec2 size, const HiveState& hv);
    void intChoice(const char* id, Parameter* q, const char* title, const char* format, ImVec2 pos, ImVec2 size);
    void optionChoice(const char* id, Parameter* q, const char* title, ImVec2 pos, ImVec2 size, const char* prefix = "");
    /// @brief A 0..1 parameter as a list of percentages in fives.
    void percentChoice(const char* id, Parameter* q, const char* title, const char* name, ImVec2 pos, ImVec2 size);

    Engine& engine;
    Parameters& params;
    const Transport& transport;
    const int number;
    const HivePlayer::Settings& settings;
    const Keyed<HivePlayer>& player;
    int selected = 0;
    int lastStep = -1;
    std::array<float, hive::maxOctagons> flash{};
    std::array<int, hive::maxOctagons> playing{-1, -1, -1, -1, -1, -1, -1, -1};
    std::array<int, hive::maxOctagons> lastPlaying{-1, -1, -1, -1, -1, -1, -1, -1};
};
