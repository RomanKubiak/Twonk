#pragma once

#include <array>
#include <cstdint>

/// @file Groove.hpp
/// @brief GROOVE: dynamics over a track's steps - accents, shorter and darker soft hits, a moving
///        time, a player's unevenness - put on as a step is played; the steps stay as they are.
///
/// A preset is a curve along the bar. What it and HUMANIZE make of a step depends on nothing but
/// the settings and the step's place in time, so what is shown is what is heard, and a pattern
/// played again from its start is played the same.

namespace groove {

/// @brief The settings a track has, each a parameter "track.N.groove.<key>".
enum Field {
    preset,   ///< Into the presets; 0 is OFF.
    amount,   ///< Of everything here; at 0 the steps play as they are.
    level,    ///< How far the preset moves the level,
    decay,    ///< the decay (below 0: the other way round),
    tone,     ///< the cutoff (as the decay)
    timing,   ///< and the time.
    human,    ///< Unevenness of all four.
    loop,     ///< How long until the unevenness repeats, into @ref loopNames.
    seed,     ///< Which unevenness.
    makeup,   ///< The track's level raised by what the accents took.
    fieldCount
};

/// @brief What a setting is called and may be.
struct FieldInfo {
    const char* key;   ///< In the parameter's id.
    const char* label;   ///< On the knob.
    /// The lowest value, the highest, a knob's step ...
    float min, max, step, def;   ///< ... and the value it starts at.
};
const FieldInfo& info(int field);

constexpr int loopCount = 4;   ///< Choices of LOOP.
constexpr const char* loopNames[loopCount] = {"1 BAR", "2 BARS", "4 BARS", "NEVER"};   ///< Their names; the last never repeats.
constexpr int barTicks = 96;   ///< Transport ticks (24 PPQN) in a 4/4 bar.

/// @brief A track's settings.
struct Settings {
    Settings();
    std::array<float, fieldCount> v;   ///< By @ref Field.
    bool on() const { return v[preset] >= 0.5f && v[amount] > 0.0f; }   ///< @brief Whether it does anything: a preset is chosen and AMOUNT is up.
};

/// @brief What is done to a hit.
struct Point {
    float level = 1.0f;   ///< multiplies the step's, up to 1
    float decay = 0.0f;   ///< added to the step's
    float tone = 0.0f;    ///< added to the step's cutoff
    float time = 0.0f;    ///< a fraction of the step, late (> 0) or early
};

// ---- the presets. A session keeps a preset's number: new ones go at the end of the table.
int presetCount();                  ///< @brief With OFF and FLAT (no curve: for HUMANIZE alone).
const char* presetName(int preset);
int presetGroup(int preset);        ///< @brief The instruments it is for, into @ref groupName.
int presetSwing(int preset);        ///< @brief The SWING that goes with it, 50 to 75 %.
int groupCount();
const char* groupName(int group);

/// @brief A preset's curve, whole, at a step of a track with @p ticksPerStep.
///
/// The curves are in sixteenths: an eighth or a quarter takes the one it falls on, the second of
/// two 1/32s plays its sixteenth's softer. Triplets go along the curve a step at a time.
Point curve(int preset, int step, int ticksPerStep);

/// @brief The preset as the settings take it, without the unevenness.
Point shaped(const Settings& s, int step, int ticksPerStep);

/// @brief What is done to step @p step played at transport tick @p tick.
Point at(const Settings& s, int step, std::int64_t tick, int ticksPerStep);

}  // namespace groove
