#pragma once

/// @file Describe.hpp
/// @brief What the tr707 cell says it is: its outputs, values and meters (its test has them too).
#include <cstdio>

#include "runtime/Cell.hpp"

namespace tr {

/// @brief The faders, left to right, each with an output of its own as the unit's rear has them.
constexpr int channels = 10;
struct Channel {
    const char* id;
    const char* label;
};
constexpr Channel channelList[channels] = {{"bass", "BASS"}, {"snare", "SNARE"}, {"low", "LOW TOM"}, {"mid", "MID TOM"}, {"hi", "HI TOM"},
                                           {"rim", "RIM/COW"}, {"clap", "CLAP/TAMB"}, {"hat", "HI-HAT"}, {"crash", "CRASH"}, {"ride", "RIDE"}};

/// @brief The values: a LEVEL fader per channel, then the trim of them all. The meters: each channel's level.
enum ParamId { pLevel, pTrim = pLevel + channels, paramCount };

inline void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "tr707");
    d.instances = 1;
    cell::setCategory(d, "drum machine");
    cell::setAudio(d, 0, channels, 0, 0);
    cell::setMidi(d, cell::midiNote, 0);
    char id[24];
    for (const Channel& c : channelList) {
        std::snprintf(id, sizeof id, "%s.level", c.id);
        cell::addParam(d, id, c.label, "LEVEL", 0.0f, 1.0f, 0.75f, cell::slider);
    }
    cell::addParam(d, "trim", "TRIM", "OUTPUT", -24.0f, 12.0f, 0.0f);
    for (const Channel& c : channelList) cell::addMeter(d, c.id, cell::level);
}

}  // namespace tr
