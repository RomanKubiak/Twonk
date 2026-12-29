#pragma once

/// @file Describe.hpp
/// @brief What the dexed cell says it is: its values and meters (the panel's test has them too).
#include <string>

#include "Cards.hpp"
#include "runtime/Cell.hpp"
#include "Voice.hpp"

namespace dx {

/// @brief The first: what a hand wants most, over every voice; the core can modulate the first 64 there are.
enum FrontId { vLevel, vBright, vAttack, vDecay, vRelease, vCutoff, vReso, vDetune, vWidth, vGlide, vPitchWheel, vModWheel, frontCount };
/// @brief Then the voice's own 145, from here; those worth modulating before the others (@ref order).
constexpr int voiceFirst = frontCount, voiceValues = 6 * opFields + commonFields;
enum LateId {
    vOn = voiceFirst + voiceValues,   ///< six: an operator sounds
    vBank = vOn + 6, vProgram, vEngine, vMode, vUnison, vVoices, vSteps, vBendRange, vTune,
    vHands,                           ///< WHEEL, TOUCH, BREATH, FOOT: how far, and whether to pitch, level, envelope
    vChannel = vHands + 16, vNote, vVelocity, vHit,
    vName,                            ///< 32: no values, their texts are the names in the cartridge BANK looks at
    vCard = vName + cardVoices,       ///< ... and the names of the user's cartridges
    valueCount = vCard + userCards
};
constexpr int cards = ownCards + userCards, programs = cards * cardVoices;
constexpr int startProgram = 87;   ///< E.-PIANO
enum MeterId { mOut, mHeat, mKeys, mNote, mOp, mStep = mOp + 6, meterCount = mStep + 6 };

/// @brief Which byte of the voice each of the 145 values is, in their order here.
inline const std::array<std::uint8_t, voiceValues>& order()
{
    static const std::array<std::uint8_t, voiceValues> all = [] {
        std::array<std::uint8_t, voiceValues> o{};
        std::array<bool, nameAt> taken{};
        int n = 0;
        const auto add = [&](int byte) {
            if (!taken[static_cast<std::size_t>(byte)]) taken[static_cast<std::size_t>(byte)] = true, o[static_cast<std::size_t>(n++)] = static_cast<std::uint8_t>(byte);
        };
        for (const int c : {cFeedback, cSpeed, cDelay, cPitch, cAmp, cPitchSens, cAlgorithm}) add(commonAt + c);
        for (const int f : {fLevel, fCoarse, fFine, fDetune, fR1, fR2, fR4})
            for (int op = 0; op < 6; ++op) add(opAt(op) + f);
        for (int op = 0; op < 6; ++op)
            for (int f = 0; f < opFields; ++f) add(opAt(op) + f);
        for (int c = 0; c < commonFields; ++c) add(commonAt + c);
        return o;
    }();
    return all;
}

inline void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "dexed");
    d.instances = 1;
    cell::setCategory(d, "synth");
    cell::setAudio(d, 0, 2, 0, 1);
    cell::setMidi(d, cell::midiNote | cell::midiControl | cell::midiChannelPressure | cell::midiPitchBend, 0);
    cell::addParam(d, "level", "LEVEL", "OUT", -24.0f, 24.0f, 0.0f);
    cell::addParam(d, "bright", "BRIGHT", "ALL", -1.0f, 1.0f, 0.0f);
    cell::addParam(d, "attack", "ATTACK", "ALL", -1.0f, 1.0f, 0.0f);
    cell::addParam(d, "decay", "DECAY", "ALL", -1.0f, 1.0f, 0.0f);
    cell::addParam(d, "release", "RELEASE", "ALL", -1.0f, 1.0f, 0.0f);
    cell::addParam(d, "cutoff", "CUTOFF", "FILTER", 0.0f, 1.0f, 1.0f);
    cell::addParam(d, "reso", "RESONANCE", "FILTER", 0.0f, 1.0f, 0.0f);
    cell::addParam(d, "detune", "DETUNE", "UNISON", 0.0f, 1.0f, 0.4f);
    cell::addParam(d, "width", "WIDTH", "OUT", 0.0f, 1.0f, 0.3f);
    cell::addParam(d, "glide", "GLIDE", "KEYS", 0.0f, 99.0f, 0.0f);
    cell::addParam(d, "wheel.pitch", "PITCH", "WHEEL", -1.0f, 1.0f, 0.0f);
    cell::addParam(d, "wheel.mod", "MOD", "WHEEL", 0.0f, 1.0f, 0.0f);
    for (const int byte : order()) {
        if (byte < commonAt) {
            const int op = 6 - byte / 21;
            const Field& f = opField[byte % 21];
            cell::addFollowing(d, ("op" + std::to_string(op) + "." + f.id).c_str(), f.label, ("OP " + std::to_string(op)).c_str(), f.most);
        } else {
            const Common& c = commonField[byte - commonAt];
            cell::addFollowing(d, c.id, c.label, c.group, c.most);
        }
    }
    for (int op = 1; op <= 6; ++op) cell::addOption(d, ("op" + std::to_string(op) + ".on").c_str(), "SOUNDS", ("OP " + std::to_string(op)).c_str(), {}, 1, cell::toggle);
    cell::addParam(d, "bank", "CARTRIDGE", "PROGRAM", 0.0f, static_cast<float>(cards - 1), static_cast<float>(startProgram / cardVoices));
    cell::addParam(d, "program", "PROGRAM", "PROGRAM", 0.0f, static_cast<float>(programs - 1), static_cast<float>(startProgram));
    cell::addOption(d, "engine", "ENGINE", "SOUND", {"MODERN", "MARK I", "OPL"}, 1, cell::radio);
    cell::addOption(d, "mode", "KEYS", "KEYS", {"POLY", "MONO"}, 0, cell::radio);
    cell::addOption(d, "unison", "UNISON", "KEYS", {"OFF", "2", "3", "4"}, 0, cell::radio);
    cell::addParam(d, "voices", "NOTES AT ONCE", "KEYS", 1.0f, 16.0f, 16.0f);
    cell::addOption(d, "glide.steps", "GLIDE BY", "KEYS", {"SLIDE", "SEMITONES"}, 0, cell::radio);
    cell::addParam(d, "bend", "BEND RANGE", "KEYS", 0.0f, 24.0f, 2.0f);
    cell::addParam(d, "tune", "TUNE", "KEYS", -100.0f, 100.0f, 0.0f);
    for (const auto& [id, group] : std::initializer_list<std::pair<const char*, const char*>>{{"wheel", "MOD WHEEL"}, {"touch", "AFTERTOUCH"}, {"breath", "BREATH"}, {"foot", "FOOT"}}) {
        const bool wheel = id == std::string("wheel");
        cell::addParam(d, (std::string("by.") + id).c_str(), "HOW FAR", group, 0.0f, 99.0f, wheel ? 50.0f : 0.0f);
        cell::addOption(d, (std::string(id) + ".to.pitch").c_str(), "PITCH", group, {}, wheel ? 1 : 0, cell::toggle);
        cell::addOption(d, (std::string(id) + ".to.level").c_str(), "LEVEL", group, {}, 0, cell::toggle);
        cell::addOption(d, (std::string(id) + ".to.env").c_str(), "ENVELOPE", group, {}, 0, cell::toggle);
    }
    cell::addParam(d, "channel", "MIDI CHANNEL", "KEYS", 0.0f, 16.0f, 0.0f);
    cell::addParam(d, "note", "NOTE", "PLAY", 0.0f, 127.0f, 48.0f);
    cell::addParam(d, "velocity", "VELOCITY", "PLAY", 1.0f, 127.0f, 100.0f);
    cell::addOption(d, "hit", "HIT", "PLAY", {}, 0, cell::button);
    for (int i = 0; i < cardVoices; ++i) cell::addParam(d, ("name" + std::to_string(i)).c_str(), "NAME", "LIST", 0.0f, 1.0f, 0.0f);
    for (int i = 0; i < userCards; ++i) cell::addParam(d, ("card" + std::to_string(i)).c_str(), "CARTRIDGE", "LIST", 0.0f, 1.0f, 0.0f);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "heat", cell::level);
    cell::addMeter(d, "keys", cell::level);
    cell::addMeter(d, "note", cell::latest);
    for (int op = 1; op <= 6; ++op) cell::addMeter(d, ("op" + std::to_string(op)).c_str(), cell::latest);
    for (int op = 1; op <= 6; ++op) cell::addMeter(d, ("step" + std::to_string(op)).c_str(), cell::latest);
}

}  // namespace dx
