#pragma once

#include "DrumSynth.hpp"
#include "SAMPLER/SamplePacks.hpp"

#include <array>
#include <string>

/// @file DrumPresets.hpp
/// @brief The starting sounds of the drum synth.

/// @brief One starting sound.
struct DrumPreset {
    std::string name;       ///< Name in the picker, e.g. "KICK".
    std::string shortName;  ///< Name on the track, e.g. "BD".
    TrackPalette palette;   ///< Colours of a track playing this sound.
    std::string group;      ///< Where the picker files it (a RackAttack kit), or empty: the picker's first group.
    std::array<float, DrumSynth::paramCount> values{};  ///< A value for every sound parameter.
};

/// @brief The list of starting sounds. New ones go at the end: sessions store the index.
class DrumPresets {
public:
    static int count();                       ///< @brief How many presets there are.
    static const DrumPreset& at(int index);   ///< @brief Preset @p index (clamped into the list).
    static int defaultFor(int voice);         ///< @brief The preset a drum synth track starts with.
};
