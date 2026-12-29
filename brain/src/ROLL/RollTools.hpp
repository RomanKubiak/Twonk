#pragma once

#include "SynthPattern.hpp"

#include <cstdint>
#include <vector>

/// @file RollTools.hpp
/// @brief The piano roll's tools: what they make of the notes chosen. Each takes the roll's notes and the ids of those it is
///        for, and gives back all of them as they become; nothing here keeps anything, so a setting moved is worked out
///        again from how the notes were.
namespace rolltools {

using Note = SynthPattern::Note;   ///< a note of the roll
using Notes = std::vector<Note>;   ///< all of a roll's
using Ids = std::vector<std::uint32_t>;   ///< Note::id of those chosen

bool in(const Ids& ids, std::uint32_t id);   ///< whether @p id is one of them

/// @brief QUANTIZE's settings: onto a grid, some of the way or all of it.
struct Quantize {
    int grid = SynthPattern::fine;   ///< in fine parts
    float strength = 1.0f;           ///< how far of the way, 0..1
    int swing = 50;                  ///< where every other line of the grid lies, 50..75 % of two
    bool starts = true, ends = false;   ///< what is moved: where notes begin, where they end
};
/// @brief The starts, the ends or both moved towards the nearest line of the grid.
Notes quantize(const Notes& notes, const Ids& ids, const Quantize& q);

/// @brief HUMANIZE's settings: how uneven the notes chosen become.
struct Humanize {
    float time = 0.3f, velocity = 0.3f, length = 0.2f;   ///< 0..1; at 1: half a step, 60 of velocity, 80 % of the length either way
    int seed = 1;                    ///< which unevenness: the same one gives the same notes
};
/// @brief Each note a little off, mostly by little, by its id and the seed.
Notes humanize(const Notes& notes, const Ids& ids, const Humanize& h);

/// @brief A GROOVE preset (Groove.hpp) put on the notes: their velocities along its curve, their places by its time and swing.
struct Feel {
    int preset = 2;                  ///< its number in Groove.hpp; 0 leaves the notes alone
    float level = 1.0f, time = 1.0f;   ///< 0..1, how much of its velocities, and of its time and swing
    float length = 0.0f;             ///< by its decay
};
/// @brief The preset put on the notes chosen. @p ticksPerStep is the roll's, for where in the bar a step is.
Notes feel(const Notes& notes, const Ids& ids, const Feel& f, int ticksPerStep);

/// @brief A new part out of the notes chosen: their pitches played in the rhythm a GROOVE preset accents.
struct Generate {
    /// @brief Which pitch a hit takes: through them in turn, by chance, the lowest on the accents, or all at once.
    enum Order : int { up, down, upDown, random, bassTop, chord, orders };
    int preset = 2;                  ///< its number in Groove.hpp
    float density = 0.5f;            ///< how many of the steps are hit
    int order = random;              ///< an @ref Order
    float gate = 0.8f;               ///< of the way to the next hit
    float vary = 0.25f;              ///< how much each bar differs from the first
    float octaves = 0.0f;            ///< how often a note jumps one
    int seed = 1;                    ///< which part: the same one gives the same notes
};
const char* orderName(int order);   ///< "UP DOWN"
/// @brief ... over @p from to @p to (fine parts), in place of what is chosen and lies there. @p made: the new notes' ids are
///        0, the last so many of what comes back.
Notes generate(const Notes& notes, const Ids& ids, const Generate& g, int from, int to, int ticksPerStep, int& made);

/// @brief One note into many.
struct Chop {
    int parts = 4;                   ///< at most; a short note into fewer, none under SynthPattern::shortest
    int preset = 0;                  ///< a GROOVE preset over them; 0 none
    float amount = 1.0f;             ///< of the preset
    float gate = 0.8f;               ///< how much of each part sounds
    float ramp = 0.0f;               ///< -1 dies away .. 1 grows
    float speed = 0.0f;              ///< -1 slows down .. 1 gets faster
    float thin = 0.0f;               ///< parts the preset plays softer than this are left out
    int climb = 0;                   ///< semitones from part to part (on the slicer: slices)
    bool walk = false;               ///< a sound linked to it goes on from part to part, not from its start each time
};
/// @brief Each note chosen cut into parts. @p made: how many there are, the last of what comes back, their ids 0.
Notes chop(const Notes& notes, const Ids& ids, const Chop& c, int& made);

/// @brief Each note chosen as long as up to the next one's start (a chord's together).
Notes legato(const Notes& notes, const Ids& ids, int fineLength);

}  // namespace rolltools
