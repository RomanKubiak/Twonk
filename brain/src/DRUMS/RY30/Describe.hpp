#pragma once

/// @file Describe.hpp
/// @brief What the ry30 cell says it is: its pads, its values and meters (its test has them too).
#include <cstdio>

#include "runtime/Cell.hpp"
#include "Voices.hpp"

namespace ry {

/// @brief The pads: two banks of twelve in the unit's order, A to L, with its Dry Kit and its Perc 1. The voice
///        is one of the preset 96, by number.
struct Pad {
    const char* id;
    const char* label;
    int note, voice;
};
constexpr int pads = 24;
constexpr Pad padList[pads] = {
    {"tom1", "TOM 1", 47, 34}, {"tom2", "TOM 2", 45, 35}, {"tom3", "TOM 3", 43, 36}, {"open", "HAT OPEN", 46, 56},
    {"cup", "RIDE CUP", 53, 61}, {"side", "SIDE", 37, 30}, {"kick", "KICK", 36, 1}, {"snare", "SNARE", 38, 15},
    {"tom4", "TOM 4", 41, 37}, {"closed", "HAT CLS", 42, 55}, {"crash", "CRASH", 49, 60}, {"shaker", "SHAKER", 82, 80},
    {"heel", "CGA HEEL", 71, 76}, {"slap", "CGA SLAP", 72, 75}, {"clave", "CLAVE", 75, 71}, {"bongohi", "BONGO HI", 60, 68},
    {"bongolo", "BONGO LO", 61, 69}, {"agogolo", "AGOGO LO", 68, 66}, {"mute", "CGA MUTE", 62, 74}, {"congahi", "CONGA HI", 63, 72},
    {"congalo", "CONGA LO", 64, 73}, {"timblo", "TIMBL LO", 66, 83}, {"timbhi", "TIMBL HI", 65, 82}, {"agogohi", "AGOGO HI", 67, 65}};
constexpr int channels = 4;   ///< STEREO left, right, INDIV 1, INDIV 2.

/// @brief The values: the trim, then eight of each pad. The meters: a letter's last hit, 0 to a half for the
///        first bank's pad, over it for the second's.
enum ParamId {
    pTrim, pVoice, pLevel = pVoice + pads, pTune = pLevel + pads, pPan = pTune + pads, pDecay = pPan + pads, pFilter = pDecay + pads, pBalance = pFilter + pads,
    pOut = pBalance + pads, paramCount = pOut + pads
};

inline void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "ry30");
    d.instances = 1;
    cell::setCategory(d, "drum machine");
    cell::setAudio(d, 0, channels, 0, 0);
    cell::setMidi(d, cell::midiNote, 0);
    cell::addParam(d, "trim", "TRIM", "OUTPUT", -24.0f, 12.0f, 0.0f);
    char id[24];
    const auto each = [&](const char* what, const char* label, float min, float max) {
        for (const Pad& p : padList) {
            std::snprintf(id, sizeof id, "%s.%s", p.id, what);
            cell::addParam(d, id, label, p.label, min, max, what[0] == 'v' ? static_cast<float>(p.voice) : 0.0f, cell::slider);
        }
    };
    each("voice", "VOICE", 0.0f, static_cast<float>(voices - 1));
    each("level", "LEVEL", -30.0f, 0.0f);
    each("tune", "TUNE", -24.0f, 24.0f);
    each("pan", "PAN", -15.0f, 15.0f);
    each("decay", "DECAY", -32.0f, 32.0f);
    each("filter", "FILTER", -72.0f, 24.0f);
    each("balance", "BALANCE", -24.0f, 24.0f);
    each("out", "OUTPUT", 0.0f, 2.0f);
    for (int c = 0; c < bankPads; ++c) {
        std::snprintf(id, sizeof id, "pad%c", 'a' + c);
        cell::addMeter(d, id, cell::level);
    }
}

}  // namespace ry
