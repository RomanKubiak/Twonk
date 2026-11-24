#pragma once

#include "Hive.hpp"
#include "View.hpp"

#include <array>
#include <string>

class Engine;
class Parameter;
class Parameters;
class Transport;

/// @brief The HIVE as its parameters have it, read once for the screen or the scheduler.
struct HiveState {
    hive::Layout layout{};
    std::array<hive::Generator, hive::maxOctagons> gens{};
    std::array<hive::Pattern, hive::maxOctagons> patterns{};   ///< logic applied
    std::vector<hive::Side> outline;
    std::vector<int> weight;    ///< indispensability over the length, for ACCENT
    int sides = 0;              ///< the outline's sides
    int length = 0;             ///< steps played: sides plus LENGTH, 1..64 (0: no hive)
    int ticksPerStep = 6;
    bool twosOnTop = false;
    struct Voice {
        int target = 0;         ///< see HiveView::targetName
        int note = 60, velocity = 100;
        float accent = 0.5f, gate = 0.5f;
        bool mute = false;
    };
    std::array<Voice, hive::maxOctagons> voices{};
    /// @brief Step @p step's velocity for octagon @p o, ACCENT scaling it by the step's weight.
    int velocityAt(int o, int step) const;
};

/// @brief The HIVE page: rhythm generators on octagons.
///
/// Up to four octagons, placed by tapping the grid beside the hive; each one a generator -
/// EUCLID, METRIC (weight), INDISP (Barlow's indispensability), BITWISE or MODULO - played on
/// a sampler track, a drum synth voice or any synth engine the 1601 can play. The hive's
/// outline sets the step count (one step a side; LENGTH shortens or lengthens it), every
/// octagon runs it in time with the transport, and one touching others can take their
/// pattern in with AND, OR, XOR or NOT. The playing step lights its side of the outline and
/// its dot in every octagon's ring. Everything is a "hive.*" parameter.
class HiveView : public View {
public:
    HiveView(Engine& engine, Parameters& params, const Transport& transport) : engine(engine), params(params), transport(transport) {}

    const char* name() const override { return "HIVE"; }
    const char* alias() const override { return "hive"; }
    TabColours tabColours() const override { return {{IM_COL32(200, 150, 60, 255), IM_COL32(60, 170, 160, 255)}, 2}; }
    void draw(ImVec2 pos, ImVec2 size) override;

    static void registerParameters(Parameters& params);
    static HiveState read(const Parameters& params);
    /// @brief The targets: OFF, SAMPLER 1-16, DRUM 1-16, then the 1601's engines.
    static int targetCount();
    static std::string targetName(int target);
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
    int selected = 0;
    int lastStep = -1;
    std::array<float, hive::maxOctagons> flash{};
};
