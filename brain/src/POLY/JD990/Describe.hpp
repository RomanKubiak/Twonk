#pragma once

/// @file Describe.hpp
/// @brief What the jd990 cell says it is: its values and meters (the panel's test has them too).
#include "runtime/Cell.hpp"
#include "Controls.hpp"

namespace jd {

enum MeterId { mIn, mOut, mVoices, mBusy, mWaves, meterCount };
constexpr int startProgram = 0;      ///< Deep SEAmphony

inline void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "jd990");
    d.instances = 1;
    cell::setCategory(d, "synth");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::setMidi(d, cell::midiNote | cell::midiControl | cell::midiChannelPressure | cell::midiPitchBend, 0);
    cell::addParam(d, "level", "LEVEL", "INSERT", -24.0f, 24.0f, 0.0f);
    cell::addParam(d, "bend", "BEND", "PLAY", -1.0f, 1.0f, 0.0f);
    cell::addParam(d, "wheel", "WHEEL", "PLAY", 0.0f, 1.0f, 0.0f);
    cell::addParam(d, "touch", "TOUCH", "PLAY", 0.0f, 1.0f, 0.0f);
    for (const Place& p : places) {
        char id[cell::nameSize], group[cell::nameSize];
        if (p.tone >= 0) {
            std::snprintf(id, sizeof id, "%c.%s", 'a' + p.tone, p.control->id);
            std::snprintf(group, sizeof group, "TONE %c", 'A' + p.tone);
        } else {
            std::snprintf(id, sizeof id, "%s", p.control->id);
            std::snprintf(group, sizeof group, "%s", p.control->group);
        }
        cell::addFollowing(d, id, p.control->label, group, p.control->max);
    }
    cell::addParam(d, "program", "PROGRAM", "PATCH", 0.0f, static_cast<float>(patches - 1), static_cast<float>(startProgram));
    cell::addParam(d, "channel", "MIDI CHANNEL", "INSERT", 0.0f, 16.0f, 0.0f);
    cell::addOption(d, "input", "INPUT", "INSERT", {"PASSES BY", "INTO EFFECTS"}, 0, cell::toggle);
    cell::addParam(d, "thru", "INPUT LEVEL", "INSERT", 0.0f, 1.0f, 1.0f);
    cell::addOption(d, "analog", "ANALOG OUT", "INSERT", {}, 0, cell::toggle);
    cell::addOption(d, "power", "POWER", "INSERT", {}, 1, cell::toggle);
    cell::addParam(d, "note", "NOTE", "PLAY", 0.0f, 127.0f, 60.0f);
    cell::addParam(d, "velocity", "VELOCITY", "PLAY", 1.0f, 127.0f, 100.0f);
    cell::addOption(d, "hit", "HIT", "PLAY", {}, 0, cell::button);
    for (const char* id : {"in", "out", "voices", "busy", "waves"}) cell::addMeter(d, id, cell::level);
}

}  // namespace jd
