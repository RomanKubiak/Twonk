#pragma once

#include "SynthPatches.hpp"

#include <cstddef>

/// @file SynthPresets.hpp
/// @brief Starting points for the odyssey voices, each built around one feature.
///
/// These exist to be played rather than admired: between them they reach every part of
/// the engine that is hard to find by dragging sliders - the duophonic ring modulator,
/// the sample & hold, hard sync, the three filter types and the circuit drive models.
/// If something sounds wrong, loading the preset that exercises it says whether the
/// fault is in the patch or in the engine.

/// @brief One preset: a name, what it is for, and the settings that make it.
struct SynthPreset {
    /// @brief A parameter and the value it takes, in the parameter's own units
    /// (Hz, seconds, an option index) - not wire values.
    struct Setting {
        odyssey::Param id;   ///< the board's parameter
        float value;   ///< in its own units, as above
    };
    /// @brief One modulation slot: how deep, and from where.
    struct Mod {
        SynthPatches::Slot slot;   ///< the parameter it drives
        odyssey::ModSrc src;   ///< what drives it
        float depth;            ///< -1..1
    };

    const char* name;   ///< as the picker shows it
    const char* blurb;          ///< the feature it is here to show
    const Setting* settings;   ///< @ref settingCount of them, a static table
    std::size_t settingCount;   ///< how many
    const Mod* mods;   ///< @ref modCount of them, a static table
    std::size_t modCount;   ///< how many
};

/// @brief Every preset, in the order the picker shows them.
const SynthPreset* synthPresets();

/// @brief How many @ref synthPresets returns.
std::size_t synthPresetCount();

/// @brief Load preset @p index into @p voice.
///
/// Every parameter is written, not just the ones the preset names: a preset that left the
/// rest alone would sound different depending on what was loaded before it.
void applySynthPreset(SynthPatches& patches, int voice, std::size_t index);
