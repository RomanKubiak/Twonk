#pragma once

#include "CORE/Few.hpp"
#include "Hive.hpp"
#include "Seq1601.hpp"

#include <array>
#include <cstdint>
#include <vector>

class Parameter;
class Parameters;

/// @file HivePlayer.hpp
/// @brief A HIVE as it is set and as it plays: rhythm generators on octagons.

/// @brief What a HIVE is set to. Plain memory: it goes to the HIVE's cell as it is.
struct HiveSettings {
    struct Voice {
        int target = 0;                ///< see HiveView::targetName
        int note = 60, velocity = 100;
        float accent = 0.5f, gate = 0.5f;
        bool mute = false;
        int clock = hive::clockHive;   ///< HIVE, SYNC or FREE
        int ticksPerStep = 6;          ///< SYNC: its division's ticks (HIVE: the hive's)
        int bpm = 120;                 ///< FREE: its tempo, a step a 16th of it
    };
    hive::Layout layout{};
    std::array<hive::Generator, hive::maxOctagons> gens{};
    std::array<Voice, hive::maxOctagons> voices{};
    int offset = 0;                    ///< LENGTH: steps more or less than the outline's sides
    int ticksPerStep = 6;
    bool twosOnTop = false;
};

/// @brief A HIVE worked out from its settings: the outline, the step count and every pattern.
struct HiveState : HiveSettings {
    std::vector<hive::Side> outline;
    std::array<hive::Pattern, hive::maxOctagons> patterns{};
    std::vector<int> weight;    ///< indispensability over the length, for ACCENT
    int sides = 0;              ///< the outline's sides
    int length = 0;             ///< steps played: sides plus LENGTH, 1..64 (0: no hive)
    explicit HiveState(const HiveSettings& settings);
};

/// @brief A HIVE playing: its octagons are its lanes. Its hits go to NoteSink::hit.
class HivePlayer {
public:
    /// @brief One HIVE's parameters, in the order @ref registerParameters adds them.
    enum Common : int { cOffset, cDivision, cMetre, commonCount };
    enum Of : int { oOn, oCol, oRow, oAlgo, oFill, oRotate, oA, oB, oOp, oLogic, oTarget, oNote, oVel, oAccent, oGate, oMute, oClock, oSync, oBpm, ofCount };
    struct Settings {
        std::array<Parameter*, commonCount> common{};
        std::array<std::array<Parameter*, ofCount>, hive::maxOctagons> octagon{};
    };
    /// @brief The settings from the parameters (every frame).
    static HiveSettings read(const Settings& from);
    void set(const HiveSettings& s) { settings = s; }

    int shownStep(int octagon) const { return shown[static_cast<std::size_t>(octagon)]; }   ///< as heard, -1 when it stands
    void showUpTo(std::uint64_t frame);
    void stop(Seq1601::NoteSink&) { rest(~std::uint32_t{0}); }

    // --- for playWindow (KeyTrigger.hpp) ----------------------------------------------------
    int lanes() const { return hive::maxOctagons; }
    void transport(bool running, std::int64_t now, Seq1601::NoteSink& notes);
    void playTick(std::int64_t tick, std::uint64_t frame, double framesPerTick, std::uint32_t lanes, Seq1601::NoteSink& notes);
    void playFree(std::int64_t now, std::int64_t horizon, double rate, std::uint32_t lanes, bool atOnce, Seq1601::NoteSink& notes);
    bool startLanes(std::uint32_t which, std::uint32_t others, std::int64_t from);
    void stopLanes(std::uint32_t which, std::uint32_t) { rest(which); }
    void onTheGrid() { origin.fill(0); }
    void keyStart() {}
    std::int64_t cycleTicks(int o) const { return static_cast<std::int64_t>(length) * std::max(1, ticksOf(o)); }

private:
    int ticksOf(int o) const
    {
        const HiveSettings::Voice& v = settings.voices[static_cast<std::size_t>(o)];
        return std::max(1, v.clock == hive::clockSync ? v.ticksPerStep : settings.ticksPerStep);
    }
    void play(int o, int step, double stepSeconds, double stepFrames, std::uint64_t frame, Seq1601::NoteSink& notes);
    void rest(std::uint32_t lanes);

    HiveSettings settings;
    // worked out at the start of each window
    int length = 0;
    std::array<hive::Pattern, hive::maxOctagons> patterns{};
    std::array<int, hive::maxSteps> weight{};
    // where it is
    std::array<std::int64_t, hive::maxOctagons> origin{};   ///< the tick each octagon's first step falls on
    std::array<double, hive::maxOctagons> freeNext{};
    std::array<std::int64_t, hive::maxOctagons> freeStep{};
    std::array<bool, hive::maxOctagons> freeRunning{};
    double rate = 48000.0;
    struct Shown { std::uint64_t frame = 0; int octagon = 0, step = 0; };
    Few<Shown, 128> queue;
    std::array<int, hive::maxOctagons> shown{-1, -1, -1, -1, -1, -1, -1, -1};
};
