#pragma once

#include <cstddef>
#include <string>

/// @file Stardust.hpp
/// @brief The Stardust plugin's 22 parameters, as the effects stick's MiniHost maps them to
///        MIDI CC 1-22 (limbs/stardust/stardust_cc_mapping.txt).
namespace stardust {

constexpr int paramCount = 22;  ///< Parameter i is CC i + 1.
constexpr int unitCount = 4;    ///< Units on the effects host (a stereo pair and a MIDI channel each).
constexpr int groupCount = 5;

/// @brief One parameter: where it sits, what it is called and its range on the plugin's panel.
struct Param {
    int group = 0;            ///< 0 bass, 1 stereo, 2 multiband, 3 wideband, 4 treble.
    const char* key = "";     ///< Id after "stardust.": "bass.freq", ...
    const char* label = "";   ///< Short name for the screen.
    float min = 0.0f;         ///< Panel value at CC 0 ...
    float max = 1.0f;         ///< ... and at CC 127.
    int options = 0;          ///< > 0: a choice among this many (the phase rotators).
    float def = 0.0f;         ///< Default as 0..1 (an option: its index), from the stick's saved program ("Pumping House").
};

const Param& param(int index);           ///< @brief Parameter @p index (0..21, clamped).
/// @brief The parameter id of unit @p unit's (0..3) parameter @p index: "stardust.<key>" for the
///        first unit (as sessions from before the units have it), "stardust.<unit+1>.<key>" after.
std::string paramId(int unit, int index);
const char* groupName(int group);        ///< @brief "BASS ENHANCER", ...
/// @brief The CC value (0..127) for a parameter's value: 0..1, or the choice index for an option.
int ccValue(int index, float value);
/// @brief A value as the panel would show it, e.g. "104Hz", "-12.0dB", "4 POLE".
void valueText(int index, float value, char* out, std::size_t size);

}  // namespace stardust
