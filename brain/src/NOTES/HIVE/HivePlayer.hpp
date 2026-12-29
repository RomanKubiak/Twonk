#pragma once

#include "CORE/Few.hpp"
#include "Hive.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"

#include <array>
#include <cstdint>
#include <vector>

class Parameter;
class Parameters;

/// @file HivePlayer.hpp
/// @brief A HIVE as it is set and as it plays: rhythm generators on octagons.

/// @brief What a HIVE is set to. Plain memory: it goes to the HIVE's cell as it is.
struct HiveSettings {
    /// @brief What one octagon plays, and when.
    struct Voice {
        int target = 0;                ///< see HiveView::targetName
        int note = 60, velocity = 100;   ///< MIDI, 0..127 and 1..127; the velocity before ACCENT takes some of it
        float accent = 0.5f, gate = 0.5f;   ///< 0..1: how much the weak steps are played softer; a fraction of the step
        bool mute = false;             ///< it runs on, unheard
        int clock = hive::clockHive;   ///< HIVE, SYNC or FREE
        int ticksPerStep = 6;          ///< SYNC: its division's ticks (HIVE: the hive's)
        int bpm = 120;                 ///< FREE: its tempo, a step a 16th of it
    };
    hive::Layout layout{};   ///< which octagons there are, and where
    std::array<hive::Generator, hive::maxOctagons> gens{};   ///< each octagon's generator
    std::array<Voice, hive::maxOctagons> voices{};   ///< what each octagon plays
    int offset = 0;                    ///< LENGTH: steps more or less than the outline's sides
    int ticksPerStep = 6;              ///< the hive's own step, in transport ticks
    bool twosOnTop = false;            ///< the metre's order (see hive::strata)
};

/// @brief A HIVE worked out from its settings: the outline, the step count and every pattern.
struct HiveState : HiveSettings {
    std::vector<hive::Side> outline;   ///< the sides on the outside, clockwise
    std::array<hive::Pattern, hive::maxOctagons> patterns{};   ///< each octagon's hits, its logic applied
    std::vector<int> weight;    ///< indispensability over the length, for ACCENT
    int sides = 0;              ///< the outline's sides
    int length = 0;             ///< steps played: sides plus LENGTH, 1..64 (0: no hive)
    /// @brief Work it out from @p settings. An octagon on a square already taken is left out. Allocates.
    explicit HiveState(const HiveSettings& settings);
};

/// @brief A HIVE playing: its octagons are its lanes. Its hits go to NoteSink::hit.
class HivePlayer {
public:
    /// @brief One HIVE's own parameters, in the order HiveView::registerParameters adds them.
    enum Common : int { cOffset, cDivision, cMetre, commonCount };
    /// @brief Each octagon's parameters, in the same order.
    enum Of : int { oOn, oCol, oRow, oAlgo, oFill, oRotate, oA, oB, oOp, oLogic, oTarget, oNote, oVel, oAccent, oGate, oMute, oClock, oSync, oBpm, ofCount };
    /// @brief Where one HIVE's parameters are, owned by Parameters.
    struct Settings {
        std::array<Parameter*, commonCount> common{};   ///< by @ref Common
        std::array<std::array<Parameter*, ofCount>, hive::maxOctagons> octagon{};   ///< by octagon (from 0), then by @ref Of
    };
    /// @brief The settings from the parameters (every frame).
    static HiveSettings read(const Settings& from);
    void set(const HiveSettings& s) { settings = s; }   ///< what it plays from the next window on

    int shownStep(int octagon) const { return shown[static_cast<std::size_t>(octagon)]; }   ///< as heard, -1 when it stands
    void showUpTo(std::uint64_t frame);   ///< move the lights to the steps heard by @p frame (audio clock)
    void stop(Seq1601::NoteSink&) { rest(~std::uint32_t{0}); }   ///< every octagon stands; its hits end by themselves

    // --- for playWindow (KeyTrigger.hpp) ----------------------------------------------------
    /// @brief One an octagon, whether it is there or not.
    int lanes() const { return hive::maxOctagons; }
    /// @brief Before each window: standing, every octagon rests; running, the patterns are worked out from the
    ///        settings. Those allocate, so it is not for the audio thread.
    void transport(bool running, std::int64_t now, Seq1601::NoteSink& notes);
    /// @brief Transport tick @p tick, heard at @p frame: the step that falls on it, for each octagon in @p lanes that is
    ///        clocked by the hive or by SYNC.
    void playTick(std::int64_t tick, std::uint64_t frame, double framesPerTick, std::uint32_t lanes, Seq1601::NoteSink& notes);
    /// @brief The octagons in @p lanes that run FREE: their steps from @p now up to @p horizon (audio frames, @p rate a
    ///        second). With @p atOnce the hits go out for frame 0, which is now.
    void playFree(std::int64_t now, std::int64_t horizon, double rate, std::uint32_t lanes, bool atOnce, Seq1601::NoteSink& notes);
    /// @brief The octagons in @p which start over, their first step on tick @p from. Each has a clock of its own, so
    ///        @p others does not matter. @return true.
    bool startLanes(std::uint32_t which, std::uint32_t others, std::int64_t from);
    void stopLanes(std::uint32_t which, std::uint32_t) { rest(which); }   ///< the octagons in @p which stand
    void onTheGrid() { origin.fill(0); }   ///< count every octagon's steps from the transport's tick 0
    void keyStart() {}   ///< nothing: it has no START that a key would have to press
    std::int64_t cycleTicks(int o) const { return static_cast<std::int64_t>(length) * std::max(1, ticksOf(o)); }   ///< once round octagon @p o's pattern, in ticks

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
