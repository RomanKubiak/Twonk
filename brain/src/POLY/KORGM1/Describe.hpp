#pragma once

/// @file Describe.hpp
/// @brief What the korgm1 cell says it is: its values and meters (the panel's test has them too).
#include "runtime/Cell.hpp"
#include "Controls.hpp"

namespace m1 {

enum MeterId { mOut, mVoices, mBusy, meterCount };
constexpr int startProgram = 1;      ///< Piano

inline void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "korgm1");
    d.instances = 1;
    cell::setCategory(d, "synth");
    cell::setAudio(d, 0, 2, 0, 1);
    cell::setMidi(d, cell::midiNote | cell::midiControl | cell::midiChannelPressure | cell::midiPitchBend, 0);
    cell::addParam(d, "level", "LEVEL", "OUT", -24.0f, 24.0f, 0.0f);
    cell::addParam(d, "bend", "JOY < >", "PLAY", -1.0f, 1.0f, 0.0f);
    cell::addParam(d, "joy.up", "JOY UP", "PLAY", 0.0f, 1.0f, 0.0f);
    cell::addParam(d, "joy.down", "JOY DOWN", "PLAY", 0.0f, 1.0f, 0.0f);
    cell::addParam(d, "touch", "TOUCH", "PLAY", 0.0f, 1.0f, 0.0f);
    for (const Place& p : places) {
        char id[cell::nameSize], group[cell::nameSize];
        if (p.voice >= 0) {
            std::snprintf(id, sizeof id, "%c.%s", 'a' + p.voice, p.control->id);
            std::snprintf(group, sizeof group, "%s %d", p.control->group, p.voice + 1);
        } else {
            std::snprintf(id, sizeof id, "%s", p.control->id);
            std::snprintf(group, sizeof group, "%s", p.control->group);
        }
        cell::addFollowing(d, id, p.control->label, group, p.control->most);
    }
    cell::addParam(d, "program", "PROGRAM", "PROGRAM", 0.0f, static_cast<float>(programs - 1), static_cast<float>(startProgram));
    cell::addParam(d, "channel", "MIDI CHANNEL", "PLAY", 0.0f, 16.0f, 0.0f);
    cell::addParam(d, "note", "NOTE", "PLAY", 0.0f, 127.0f, 60.0f);
    cell::addParam(d, "velocity", "VELOCITY", "PLAY", 1.0f, 127.0f, 100.0f);
    cell::addOption(d, "hit", "HIT", "PLAY", {}, 0, cell::button);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "voices", cell::level);
    cell::addMeter(d, "busy", cell::level);
}

}  // namespace m1
