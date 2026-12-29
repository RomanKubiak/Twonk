#pragma once

/// @file Describe.hpp
/// @brief What the hr16b cell says it is: its pads, its sounds, its values and meters (its test has them too).
#include <cstdint>
#include <cstdio>

#include "runtime/Cell.hpp"

namespace hr {

/// @brief The sounds in its ROM, in its firmware's order: where each starts, in sixteens of bytes.
struct Sound {
    const char* name;
    std::uint16_t start;
};
constexpr Sound soundList[] = {
    {"MONSTER KICK", 0x0000}, {"TILED KICK", 0x0466}, {"BIG FOOT", 0x09c6}, {"RAP KICK", 0x0e2c}, {"TECHNO KICK", 0x18b9},
    {"WOOD KICK", 0x1ca1}, {"TIGHT KICK", 0x2146}, {"COMBI SNARE", 0x22be}, {"TECHNO SNARE", 0x27e0}, {"HI PICCOLO", 0x2dfc},
    {"MID PICCOLO", 0x39b6}, {"RAP SNARE", 0x3550}, {"90S GATED", 0x3f93}, {"REVERB SNARE", 0x43f9}, {"PUNCH SNARE", 0x502f},
    {"FAT SNARE", 0x558f}, {"AGGRO SNARE", 0x5b6c}, {"SIDESTICK", 0x5f94}, {"GATED STICK", 0x61c8}, {"CLOSED HAT", 0x65f0},
    {"MID HAT", 0x6707}, {"OPEN HAT", 0x6ab2}, {"R+B HAT", 0x7c47}, {"ROCK HAT", 0x7f36}, {"HI TOM", 0x860d},
    {"MID TOM", 0x91c6}, {"AGGRO TOM", 0x9ef6}, {"CRASH", 0xa3d9}, {"RIDE", 0xb4f1}, {"OPEN CONGA", 0xbd7e},
    {"CONGA SLAP", 0xc455}, {"BONGO", 0xc788}, {"CABASA", 0xca3c}, {"FAST CABASA", 0xca71}, {"TAMBOURINE", 0xcc48},
    {"GATED CLAPS", 0xd1a8}, {"AGOGO", 0xd459}, {"BOTTLES", 0xd7d2}, {"PIPE", 0xdcb5}, {"LIP POP", 0xdf94},
    {"PUH", 0xe2e1}, {"SCRATCH", 0xe5d0}, {"SYNTH BLOCK", 0xe7c5}, {"TORQUE WRENCH", 0xe8e9}, {"TRASH CAN", 0xf0a2},
    {"GLASS BREAK", 0xfa67}, {"JAM BLOCK", 0xffb4}};
constexpr int sounds = static_cast<int>(sizeof soundList / sizeof soundList[0]);

/// @brief The pads as the unit comes: the note, the sound, its TUNE (16: its own), how far under full it is
///        (eighths of a halving), its PAN (0 right to 6 left), its output, and the voice of the chip it plays
///        on - the hats share one, so they choke each other.
struct Pad {
    const char* id;
    const char* label;
    int note, sound, tune, under, pan, out, voice;
};
constexpr int pads = 16;
constexpr Pad padList[pads] = {
    {"kick", "KICK", 35, 0, 16, 0, 3, 0, 0},       {"snare", "SNARE", 38, 8, 16, 2, 3, 0, 1},     {"closed", "CLOSED HAT", 42, 19, 16, 4, 1, 0, 2}, {"mid", "MID HAT", 44, 20, 16, 4, 1, 0, 2},
    {"open", "OPEN HAT", 46, 21, 16, 4, 1, 0, 2},  {"claps", "CLAPS", 39, 35, 16, 0, 3, 0, 3},    {"tom1", "TOM 1", 48, 24, 16, 7, 6, 0, 6},        {"tom2", "TOM 2", 45, 25, 16, 7, 3, 0, 7},
    {"tom3", "TOM 3", 41, 25, 10, 7, 0, 0, 8},     {"tom4", "TOM 4", 63, 26, 13, 4, 2, 0, 9},     {"ride", "RIDE", 51, 28, 16, 4, 5, 0, 10},        {"crash", "CRASH", 49, 27, 16, 7, 1, 0, 11},
    {"perc1", "PERC 1", 65, 41, 16, 11, 5, 0, 13}, {"perc2", "PERC 2", 62, 43, 16, 8, 1, 0, 14},  {"perc3", "PERC 3", 67, 39, 16, 0, 4, 0, 4},      {"perc4", "PERC 4", 68, 45, 16, 0, 2, 0, 5}};
constexpr int channels = 4;   ///< OUT 1 left, right, OUT 2 left, right.

/// @brief The values: the trim, then five of each pad. The meters: each pad's last hit.
enum ParamId { pTrim, pLevel, pTune = pLevel + pads, pPan = pTune + pads, pSound = pPan + pads, pOut = pSound + pads, paramCount = pOut + pads };

inline void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "hr16b");
    d.instances = 1;
    cell::setCategory(d, "drum machine");
    cell::setAudio(d, 0, channels, 0, 0);
    cell::setMidi(d, cell::midiNote, 0);
    cell::addParam(d, "trim", "TRIM", "OUTPUT", -24.0f, 12.0f, 0.0f);
    char id[24];
    const auto each = [&](const char* what, const char* label, float min, float max, auto def) {
        for (const Pad& p : padList) {
            std::snprintf(id, sizeof id, "%s.%s", p.id, what);
            cell::addParam(d, id, label, p.label, min, max, static_cast<float>(def(p)), cell::slider);
        }
    };
    each("level", "LEVEL", -30.0f, 0.0f, [](const Pad& p) { return -0.75f * static_cast<float>(p.under); });
    each("tune", "TUNE", -16.0f, 15.0f, [](const Pad& p) { return p.tune - 16; });
    each("pan", "PAN", -3.0f, 3.0f, [](const Pad& p) { return 3 - p.pan; });
    each("sound", "SOUND", 0.0f, static_cast<float>(sounds - 1), [](const Pad& p) { return p.sound; });
    each("out", "OUT", 1.0f, 2.0f, [](const Pad& p) { return p.out + 1; });
    for (const Pad& p : padList) cell::addMeter(d, p.id, cell::level);
}

}  // namespace hr
