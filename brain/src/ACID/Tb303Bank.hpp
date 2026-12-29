#pragma once

#include "Tb303.hpp"

#include <array>
#include <cstdint>
#include <string>

class Parameters;

/// @file Tb303Bank.hpp
/// @brief Each 303's patterns, and the random pattern generator.

/// @brief One pattern: its steps and its length.
struct Tb303Pattern {
    std::array<Tb303::Step, Tb303::steps> steps{};   ///< all 16, those past @c length too
    int length = Tb303::steps;   ///< 1..16: where it turns round
};

/// @brief The patterns of the four 303s.
///
/// The steps the screen edits are the parameters "tb303.N.step.S.*" and "tb303.N.length", so
/// they are what the voice plays, what MOD can reach and what a session restores. They are the
/// voice's current pattern; the others wait here, and choosing one swaps it in: the current
/// one goes back into the bank first. A session stores the bank as lines of its own.
class Tb303Bank {
public:
    static constexpr int voices = 4;   ///< 303s
    static constexpr int patterns = 8;   ///< each 303's

    /// @brief Pattern @p pattern of @p voice (clamped).
    Tb303Pattern& at(int voice, int pattern);
    const Tb303Pattern& at(int voice, int pattern) const;   ///< the same, to read

    /// @brief The edited steps of @p voice into the bank, as its current pattern.
    void store(Parameters& params, int voice);
    /// @brief Make @p pattern the current one of @p voice: the edited steps are stored, then
    ///        replaced by @p pattern's.
    void select(Parameters& params, int voice, int pattern);
    /// @brief Write @p pattern into the edited steps of @p voice (the parameters).
    static void load(Parameters& params, int voice, const Tb303Pattern& pattern);
    /// @brief The edited steps of @p voice, as a pattern.
    static Tb303Pattern edited(Parameters& params, int voice);

    /// @brief The bank as session lines ("tb303pat V P LEN k.o.a.s.g.t ..."), the edited
    ///        patterns stored first so the current ones are in it. V and P count from 0, an octave
    ///        is written as 0 .. 2, and empty patterns are left out.
    std::string capture(Parameters& params);
    /// @brief Take one session line; @return whether it was one of the bank's.
    bool apply(const std::string& line);
    void clear();   ///< @brief Every pattern empty, the first one current (a session is about to load).
    unsigned int clears() const { return clearCount; }   ///< @brief How often @ref clear ran.

    /// @brief The random pattern generator's settings, as on the abl3's page.
    struct Random {
        int root = 0;                  ///< 0 C .. 11 B: the note the pattern centres on
        std::uint16_t scale = 0x5AD;   ///< the notes allowed, bit 0 C .. bit 11 B (natural minor)
        int octaves = 0x2;             ///< bit 0 DOWN, bit 1 the middle, bit 2 UP
        float note = 1.0f;             ///< how often a step gets a new note rather than the last one
        float gate = 0.75f;            ///< how many steps play
        float slide = 0.2f;            ///< how many slide
        float accent = 0.3f;           ///< how many are accented
        int seed = 1;   ///< another seed, another pattern
        bool operator==(const Random& o) const   ///< the same settings: Live writes only when they differ
        {
            return root == o.root && scale == o.scale && octaves == o.octaves && note == o.note && gate == o.gate && slide == o.slide &&
                   accent == o.accent && seed == o.seed;
        }
    };
    /// @brief APPLY on the generator's page: a switch. While it is on, the pattern is written again at
    ///        each change of the settings - and only then, so steps edited since, FIX SCALE or another
    ///        pattern chosen stay until something is changed.
    class Live {
    public:
        bool on() const { return enabled; }   ///< the switch
        void toggle() { enabled = !enabled, fresh = enabled; }   ///< switched on, the pattern is written at the next @ref due
        /// @brief Once a frame while the page shows: whether to write the pattern @p now gives. Settings
        ///        that moved while it did not show (@p frame jumped) or with a session loading
        ///        (@p clears moved) are not a change made here.
        bool due(const Random& now, int frame, unsigned int clears)
        {
            const bool followed = frame == lastFrame + 1 && clears == lastClears;
            const bool write = enabled && (fresh || (followed && !(now == last)));
            fresh = false;
            last = now;
            lastFrame = frame;
            lastClears = clears;
            return write;
        }

    private:
        bool enabled = false, fresh = false;   ///< on; just switched on
        Random last;
        int lastFrame = -2;
        unsigned int lastClears = 0;
    };
    /// @brief The pattern @p settings give: the same every time for the same seed.
    static Tb303Pattern generate(const Random& settings, int length);
    /// @brief @p pattern with every note moved to the nearest one @p settings allow.
    static Tb303Pattern fixScale(const Tb303Pattern& pattern, const Random& settings);
    /// @brief The generator's settings of @p voice, from its parameters.
    static Random randomOf(Parameters& params, int voice);

private:
    std::array<std::array<Tb303Pattern, patterns>, voices> bank{};
    unsigned int clearCount = 0;
};
