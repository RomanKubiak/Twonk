#pragma once

/// @file Describe.hpp
/// @brief What the virusc cell says it is: its values and meters (the panel's test has them too).
#include "runtime/Cell.hpp"
#include "Controls.hpp"

namespace virusc_cell {

enum MeterId { mOut, mKeys, mBusy, mLoad, meterCount };
constexpr int startProgram = 0;
constexpr int startKeys = 6;   ///< What the brain's processor carries with whichever program.

inline void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "virusc");
    d.instances = 1;
    cell::setCategory(d, "synth");
    cell::setAudio(d, 0, 2, 0, 1);
    cell::setMidi(d, cell::midiNote | cell::midiControl | cell::midiChannelPressure | cell::midiPitchBend, 0);
    cell::addParam(d, "level", "LEVEL", "OUT", -24.0f, 24.0f, 0.0f);
    cell::addParam(d, "bend", "BEND", "PLAY", -1.0f, 1.0f, 0.0f);
    cell::addParam(d, "wheel", "MOD WHEEL", "PLAY", 0.0f, 1.0f, 0.0f);
    cell::addParam(d, "touch", "TOUCH", "PLAY", 0.0f, 1.0f, 0.0f);
    for (const Control& c : controls) cell::addFollowing(d, c.id, c.label, c.group, c.most);
    cell::addParam(d, "program", "PROGRAM", "PROGRAM", 0.0f, static_cast<float>(programs - 1), static_cast<float>(startProgram));
    cell::addParam(d, "channel", "MIDI CHANNEL", "PLAY", 0.0f, 16.0f, 0.0f);
    cell::addParam(d, "note", "NOTE", "PLAY", 0.0f, 127.0f, 60.0f);
    cell::addParam(d, "velocity", "VELOCITY", "PLAY", 1.0f, 127.0f, 100.0f);
    cell::addOption(d, "hit", "HIT", "PLAY", {}, 0, cell::button);
    cell::addParam(d, "keys", "KEYS AT ONCE", "PLAY", 1.0f, 16.0f, static_cast<float>(startKeys));
    cell::addOption(d, "sync", "CLOCK", "PLAY", {"ITS OWN", "TWONK"}, 1);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "keys", cell::level);
    cell::addMeter(d, "busy", cell::level);
    cell::addMeter(d, "load", cell::level);
}

}  // namespace virusc_cell
