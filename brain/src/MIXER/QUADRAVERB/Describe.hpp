#pragma once

/// @file Describe.hpp
/// @brief What the quadraverb cell says it is: its values and meters (the panel's test has them too).
#include "runtime/Cell.hpp"
#include "Controls.hpp"

namespace quad {

enum MeterId { mIn, mOut, mLeds, mClip, mBusy, mSampler, meterCount };
constexpr int startProgram = 16;     ///< Concert Hall 2
constexpr float inputUnity = 0.55f;   ///< The input pot where the unit has unity gain (qv::Unit::kInputUnity)

inline void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "quadraverb");
    d.instances = 1;
    cell::setCategory(d, "reverb");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::setMidi(d, cell::midiNote | cell::midiControl | cell::midiChannelPressure | cell::midiPitchBend, 0);
    cell::addParam(d, "input", "INPUT", "UNIT", 0.0f, 1.0f, inputUnity);
    cell::addParam(d, "output", "OUTPUT", "UNIT", 0.0f, 1.0f, 1.0f);
    cell::addParam(d, "mix", "MIX", "INSERT", 0.0f, 1.0f, 1.0f);
    cell::addParam(d, "level", "LEVEL", "INSERT", -24.0f, 24.0f, 0.0f);
    cell::addParam(d, "bend", "BEND", "PLAY", -1.0f, 1.0f, 0.0f);
    cell::addParam(d, "wheel", "WHEEL", "PLAY", 0.0f, 1.0f, 0.0f);
    cell::addParam(d, "touch", "TOUCH", "PLAY", 0.0f, 1.0f, 0.0f);
    for (const Control& c : controls) cell::addFollowing(d, c.id, c.label, c.group, c.max);
    cell::addParam(d, "program", "PROGRAM", "UNIT", 0.0f, static_cast<float>(programs - 1), static_cast<float>(startProgram));
    cell::addFollowing(d, "config", "CONFIG", "UNIT", configCount - 1);
    cell::addOption(d, "dry", "DIRECT", "INSERT", {"KILLED", "PROGRAM"}, 1, cell::toggle);
    cell::addOption(d, "hiss", "HISS", "INSERT", {}, 0, cell::toggle);
    cell::addOption(d, "power", "POWER", "UNIT", {}, 1, cell::toggle);
    cell::addParam(d, "note", "NOTE", "PLAY", 0.0f, 127.0f, 60.0f);
    cell::addParam(d, "velocity", "VELOCITY", "PLAY", 1.0f, 127.0f, 100.0f);
    cell::addOption(d, "hit", "HIT", "PLAY", {}, 0, cell::button);
    cell::addOption(d, "smp.record", "RECORD", "SAMPLING", {}, 0, cell::button);
    cell::addOption(d, "smp.play", "PLAY / STOP", "SAMPLING", {}, 0, cell::button);
    for (const char* id : {"in", "out", "leds", "clip", "busy", "sampler"}) cell::addMeter(d, id, cell::level);
}

}  // namespace quad
