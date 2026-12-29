#pragma once

/// @file Describe.hpp
/// @brief What the r100 cell says it is: its sounds, its outputs, its values and meters (its test has them too).
#include <cstdio>

#include "runtime/Cell.hpp"

namespace kr {

/// @brief The sounds in the unit's own order: eight pads, three groups of them. A pad's sounds are one voice of
///        its chip, and that voice has an INDIVIDUAL output of its own: they cut each other. The note, the
///        sound's pages in the ROM (1024 words each), its LEVEL and its PAN as the unit leaves the factory.
struct Sound {
    const char* id;
    const char* label;
    int note, first, end, level, pan;
};
constexpr int pads = 8, sounds = 24;
constexpr Sound soundList[sounds] = {
    {"bd1", "BD 1", 38, 0x01, 0x005, 12, 0},
    {"sd1", "SD 1", 40, 0x17, 0x020, 15, 0},
    {"tomhi", "TOM HI", 45, 0x40, 0x046, 12, -4},
    {"tommid", "TOM MID", 48, 0x46, 0x04d, 12, 2},
    {"tomlo", "TOM LO", 52, 0x4d, 0x057, 12, 7},
    {"closed", "HH CLOSE", 44, 0xfc, 0x100, 8, 7},
    {"ride1", "RIDE 1", 54, 0xc0, 0x0d8, 12, -4},
    {"crash1", "CRASH 1", 49, 0x80, 0x0a3, 12, 2},
    {"bd2", "BD 2", 36, 0x05, 0x013, 12, 0},
    {"sd2", "SD 2", 41, 0x20, 0x030, 15, 0},
    {"cowbell", "COWBELL", 65, 0xed, 0x0f2, 12, 0},
    {"claps", "CLAPS", 42, 0x6d, 0x073, 12, 0},
    {"shaker", "SHAKER", 60, 0x3a, 0x040, 12, 0},
    {"open", "HH OPEN", 46, 0x57, 0x06d, 8, 7},
    {"ride2", "RIDE 2", 56, 0xb1, 0x0c0, 12, -7},
    {"crash2", "CRASH 2", 51, 0xa3, 0x0b1, 12, -4},
    {"bd3", "BD 3", 37, 0x13, 0x017, 12, 0},
    {"sd3", "SD 3", 39, 0x30, 0x036, 15, 0},
    {"agogo", "AGOGO", 63, 0xf2, 0x0f5, 12, 0},
    {"conga", "CONGA", 55, 0xf5, 0x0fc, 15, 0},
    {"tamb", "TAMBOURINE", 72, 0xe8, 0x0ed, 12, 2},
    {"timbale", "TIMBALE", 68, 0x73, 0x080, 15, 0},
    {"claves", "CLAVES", 84, 0x36, 0x03a, 12, 0},
    {"china", "CHINA", 58, 0xd8, 0x0e8, 12, 0}};
constexpr int channels = 10;   ///< INDIVIDUAL 1-8, then STEREO left and right.

/// @brief The values: the trim and SENS, then four of each sound. The meters: each pad's last hit, then which
///        of its three sounds it was (in thirds).
enum ParamId { pTrim, pSens, pLevel, pTune = pLevel + sounds, pPan = pTune + sounds, pOut = pPan + sounds, paramCount = pOut + sounds };

inline void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "r100");
    d.instances = 1;
    cell::setCategory(d, "drum machine");
    cell::setAudio(d, 0, channels, 0, 0);
    cell::setMidi(d, cell::midiNote, 0);
    cell::addParam(d, "trim", "TRIM", "OUTPUT", -24.0f, 12.0f, 0.0f);
    cell::addParam(d, "sens", "SENS", "MULTI", 0.0f, 15.0f, 12.0f, cell::slider);
    char id[24];
    const auto each = [&](const char* what, const char* label, float min, float max, auto def) {
        for (const Sound& s : soundList) {
            std::snprintf(id, sizeof id, "%s.%s", s.id, what);
            cell::addParam(d, id, label, s.label, min, max, static_cast<float>(def(s)), cell::slider);
        }
    };
    each("level", "LEVEL", 0.0f, 15.0f, [](const Sound& s) { return s.level; });
    each("tune", "TUNE", -8.0f, 7.0f, [](const Sound&) { return 0; });
    each("pan", "PAN", -7.0f, 7.0f, [](const Sound& s) { return s.pan; });
    each("out", "OUTPUT", 0.0f, 2.0f, [](const Sound&) { return 0; });
    for (int p = 0; p < pads; ++p) {
        std::snprintf(id, sizeof id, "pad%d", p + 1);
        cell::addMeter(d, id, cell::level);
    }
    for (int p = 0; p < pads; ++p) {
        std::snprintf(id, sizeof id, "group%d", p + 1);
        cell::addMeter(d, id, cell::level);
    }
}

}  // namespace kr
