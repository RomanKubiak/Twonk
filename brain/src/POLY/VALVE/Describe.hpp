#pragma once

/// @file Describe.hpp
/// @brief What the valve cell says it is: its values and meters (the panel's test has them too).
#include <array>

#include "runtime/Cell.hpp"

namespace valve {

/// The values, in their order. The first 64 can be modulated from the core.
enum Value {
    vCutoff, vReso, vDrive, vKeyTrack, vFilterEnv, vVcaDrive, vLevel, vOpen,
    vLevel1, vLevel2, vLevelSub, vLevelRing, vLevelNoise, vColour,
    vOct1, vSemi1, vFine1, vWave1, vWidth1,
    vOct2, vSemi2, vFine2, vWave2, vWidth2,
    vRingDrive, vRingDepth, vGlide, vMorph,
    vA1, vD1, vS1, vR1, vA2, vD2, vS2, vR2,
    vRate1, vRate2,
    vPitchLfo1, vPitchLfo2, vPitchEnv1, vPitchEnv2, vPitchNoise,
    vFilterLfo1, vFilterLfo2, vFilterEnv2, vFilterNoise, vFilterOsc1, vFilterOsc2,
    vVolLfo1, vVolLfo2, vVolEnv1, vVolEnv2, vVolNoise,
    vFold1, vFold2, vFm1, vFm2, vTune,
    vSupply, vCurrent, vSag, vHum, vHeater,   ///< these five are the last that can be modulated
    vSupplyEnv1, vSupplyEnv2, vSupplyLfo1, vSupplyLfo2, vSupplyNoise, vSupplyOsc1,
    vA3, vD3, vS3, vR3, vPitchEnv3, vFilterEnv3, vVolEnv3, vSupplyEnv3, vRate1Env3, vRate2Env3,
    vVelFilter, vVelVol, vBendRange, vWheel,
    vCross1, vCross2, vFoldMove1, vFoldMove2, vFmMove1, vFmMove2, vAge,
    lateFirst,
    vSubOct = lateFirst, vSubShape, vSlope, vPitchTo, vPowerTo,
    vTri1, vTri2, vWarpBy1, vWarpBy2, vEnv3By, vEnv3Every,
    vShape1, vShape2, vFollow1, vFollow2, vReset1, vReset2,
    vMode, vRetrig, vMatched, vChannel, vNote, vVelocity, vHit,
    vSocket,                          ///< eleven: which tube, op-amp... is in each
    vParts = vSocket + 11,            ///< texts: the parts around it
    vWarning = vParts + 11,           ///< texts: what is wrong with it
    vTube = vWarning + 11,            ///< 48 texts: a letter for its kind and its name
    vMorphTubes = vTube + 48,         ///< whether the tubes change over too, half way
    vBankOn,                          ///< B has a sound
    vBank,                            ///< B: each value of a sound once more, in the order of @c soundOf
};
/// @brief Whether value @p i is part of a sound (so of a preset, and of B); the others are how it is played, or only shown.
constexpr bool ofSound(int i)
{
    return i < vParts && i != vMorph && i != vTune && i != vBendRange && i != vChannel && i != vNote && i != vVelocity && i != vHit;
}
constexpr int soundCount = [] {
    int n = 0;
    for (int i = 0; i < vParts; ++i) n += ofSound(i);
    return n;
}();
constexpr std::array<int, soundCount> soundOf = [] {
    std::array<int, soundCount> a{};
    int n = 0;
    for (int i = 0; i < vParts; ++i)
        if (ofSound(i)) a[static_cast<std::size_t>(n++)] = i;
    return a;
}();
constexpr int valueCount = vBank + soundCount;
enum MeterId { mOut, mGate1, mGate2, mEnv1, mEnv2, mLfo1, mLfo2, mHeat, mBulbs, mWatts, mVolts, mGlow, mEnv3, mMorph, meterCount };

inline void describe(cell::Descriptor& d)
{
    using namespace cell;
    std::snprintf(d.name, sizeof d.name, "valve");
    d.instances = 1;
    setCategory(d, "synth");
    setAudio(d, 0, 2, 0, 1);
    setMidi(d, midiNote | midiControl | midiPitchBend, 0);
    const auto share = [&](const char* id, const char* label, const char* group, float def) { addParam(d, id, label, group, 0.0f, 1.0f, def); };
    const auto both = [&](const char* id, const char* label, const char* group, float def = 0.0f) { addParam(d, id, label, group, -1.0f, 1.0f, def); };
    addParam(d, "cutoff", "CUTOFF", "FILTER", 16.0f, 20000.0f, 900.0f);
    share("reso", "RESONANCE", "FILTER", 0.3f);
    share("drive", "DRIVE", "FILTER", 0.35f);
    both("key", "KEY TRACK", "FILTER", 0.5f);
    both("f.env1", "ENV 1", "TO FILTER", 0.45f);
    share("vca.drive", "DRIVE", "VCA", 0.3f);
    addParam(d, "level", "LEVEL", "OUT", -24.0f, 24.0f, 0.0f);
    share("open", "OPEN", "VCA", 0.0f);
    share("mix.osc1", "OSC 1", "MIXER", 0.7f);
    share("mix.osc2", "OSC 2", "MIXER", 0.6f);
    share("mix.sub", "SUB", "MIXER", 0.0f);
    share("mix.ring", "RING", "MIXER", 0.0f);
    share("mix.noise", "NOISE", "MIXER", 0.0f);
    share("colour", "COLOUR", "NOISE", 1.0f);
    for (int o = 1; o <= 2; ++o) {
        char id[8][nameSize], group[nameSize];
        static constexpr const char* names[] = {"oct", "semi", "fine", "wave", "width"};
        for (int i = 0; i < 5; ++i) std::snprintf(id[i], sizeof id[i], "osc%d.%s", o, names[i]);
        std::snprintf(group, sizeof group, "OSC %d", o);
        addParam(d, id[0], "OCTAVE", group, -2.0f, 2.0f, 0.0f);
        addParam(d, id[1], "SEMITONES", group, -12.0f, 12.0f, 0.0f);
        addParam(d, id[2], "FINE", group, -50.0f, 50.0f, o == 2 ? 7.0f : 0.0f);
        share(id[3], "SAW < > PULSE", group, 0.0f);
        addParam(d, id[4], "WIDTH", group, 0.05f, 0.95f, 0.5f);
    }
    share("ring.drive", "DRIVE", "RING", 0.4f);
    share("ring.depth", "DEPTH", "RING", 1.0f);
    addParam(d, "glide", "GLIDE", "PLAY", 0.0f, 3.0f, 0.0f);
    share("morph", "MORPH", "A TO B", 0.0f);
    for (int e = 1; e <= 2; ++e) {
        char id[4][nameSize], group[nameSize];
        for (int i = 0; i < 4; ++i) std::snprintf(id[i], sizeof id[i], "env%d.%c", e, "adsr"[i]);
        std::snprintf(group, sizeof group, "ENV %d", e);
        addParam(d, id[0], "ATTACK", group, 0.001f, 20.0f, 0.003f);
        addParam(d, id[1], "DECAY", group, 0.002f, 20.0f, e == 1 ? 0.5f : 0.8f);
        addParam(d, id[2], "SUSTAIN", group, 0.0f, 1.0f, e == 1 ? 0.35f : 0.8f);
        addParam(d, id[3], "RELEASE", group, 0.002f, 20.0f, 0.25f);
    }
    addParam(d, "lfo1.rate", "RATE", "LFO 1", 0.002f, 5000.0f, 4.0f);
    addParam(d, "lfo2.rate", "RATE", "LFO 2", 0.002f, 5000.0f, 0.2f);
    both("p.lfo1", "LFO 1", "TO PITCH"), both("p.lfo2", "LFO 2", "TO PITCH"), both("p.env1", "ENV 1", "TO PITCH"), both("p.env2", "ENV 2", "TO PITCH"), both("p.noise", "NOISE", "TO PITCH");
    both("f.lfo1", "LFO 1", "TO FILTER"), both("f.lfo2", "LFO 2", "TO FILTER"), both("f.env2", "ENV 2", "TO FILTER"), both("f.noise", "NOISE", "TO FILTER");
    both("f.osc1", "OSC 1", "TO FILTER"), both("f.osc2", "OSC 2", "TO FILTER");
    both("v.lfo1", "LFO 1", "TO VOLUME"), both("v.lfo2", "LFO 2", "TO VOLUME"), both("v.env1", "ENV 1", "TO VOLUME"), both("v.env2", "ENV 2", "TO VOLUME", 1.0f), both("v.noise", "NOISE", "TO VOLUME");
    share("osc1.fold", "FOLD", "OSC 1", 0.0f), share("osc2.fold", "FOLD", "OSC 2", 0.0f);
    share("osc1.fm", "FM BY OSC 2", "OSC 1", 0.0f), share("osc2.fm", "FM BY OSC 1", "OSC 2", 0.0f);
    addParam(d, "tune", "TUNE", "PLAY", -100.0f, 100.0f, 0.0f);
    addParam(d, "supply", "SUPPLY", "POWER", 20.0f, 250.0f, 150.0f);
    addParam(d, "current", "CURRENT", "POWER", 0.05f, 1.5f, 1.0f);
    share("sag", "SAG", "POWER", 0.0f);
    share("hum", "HUM", "POWER", 0.0f);
    addParam(d, "heater", "HEATERS", "POWER", 0.4f, 1.0f, 1.0f);
    both("s.env1", "ENV 1", "TO SUPPLY"), both("s.env2", "ENV 2", "TO SUPPLY"), both("s.lfo1", "LFO 1", "TO SUPPLY"), both("s.lfo2", "LFO 2", "TO SUPPLY"), both("s.noise", "NOISE", "TO SUPPLY"), both("s.osc1", "OSC 1", "TO SUPPLY");
    addParam(d, "env3.a", "ATTACK", "ENV 3", 0.001f, 20.0f, 0.8f);
    addParam(d, "env3.d", "DECAY", "ENV 3", 0.002f, 20.0f, 1.0f);
    addParam(d, "env3.s", "SUSTAIN", "ENV 3", 0.0f, 1.0f, 0.5f);
    addParam(d, "env3.r", "RELEASE", "ENV 3", 0.002f, 20.0f, 0.5f);
    both("p.env3", "ENV 3", "TO PITCH"), both("f.env3", "ENV 3", "TO FILTER"), both("v.env3", "ENV 3", "TO VOLUME"), both("s.env3", "ENV 3", "TO SUPPLY");
    both("lfo1.env3", "ENV 3 > SPEED", "LFO 1"), both("lfo2.env3", "ENV 3 > SPEED", "LFO 2");
    share("vel.filter", "TOUCH > FILTER", "PLAY", 0.2f);
    share("vel.vol", "TOUCH > VOLUME", "PLAY", 0.5f);
    addParam(d, "bend", "BEND RANGE", "PLAY", 0.0f, 24.0f, 2.0f);
    share("wheel", "WHEEL > LFO 1", "PLAY", 0.3f);
    share("osc1.cross", "CROSS BY OSC 2", "OSC 1", 0.0f), share("osc2.cross", "CROSS BY OSC 1", "OSC 2", 0.0f);
    both("osc1.fold.move", "FOLD MOVES", "OSC 1"), both("osc2.fold.move", "FOLD MOVES", "OSC 2");
    both("osc1.fm.move", "FM MOVES", "OSC 1"), both("osc2.fm.move", "FM MOVES", "OSC 2");
    share("age", "AGE", "TUBES", 0.3f);
    addOption(d, "sub.oct", "OCTAVE", "SUB", {"-1", "-2"}, 0);
    addOption(d, "sub.shape", "SHAPE", "SUB", {"TRIANGLE", "SINE"}, 0);
    addOption(d, "slope", "SLOPE", "FILTER", {"12 DB", "24 DB"}, 1);
    addOption(d, "p.to", "PITCH MOVES", "TO PITCH", {"BOTH", "OSC 1", "OSC 2"}, 0);
    addOption(d, "power.to", "WHOSE POWER", "POWER", {"ALL", "FILTER", "VCA", "OSC+RING"}, 0);
    addOption(d, "osc1.shape", "SHAPE", "OSC 1", {"SAW", "TRIANGLE"}, 0);
    addOption(d, "osc2.shape", "SHAPE", "OSC 2", {"SAW", "TRIANGLE"}, 0);
    addOption(d, "osc1.by", "MOVED BY", "OSC 1", {"LFO 1", "LFO 2", "ENV 1", "ENV 2", "ENV 3"}, 4);
    addOption(d, "osc2.by", "MOVED BY", "OSC 2", {"LFO 1", "LFO 2", "ENV 1", "ENV 2", "ENV 3"}, 4);
    addOption(d, "env3.by", "STARTED BY", "ENV 3", {"KEY", "LFO 1", "LFO 2", "CLOCK"}, 0);
    addOption(d, "env3.every", "CLOCK", "ENV 3", {"1/32", "1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS", "4 BARS"}, 3);
    addOption(d, "lfo1.shape", "SHAPE", "LFO 1", {"SINE", "TRI", "SAW", "SQUARE", "S&H"}, 0);
    addOption(d, "lfo2.shape", "SHAPE", "LFO 2", {"SINE", "TRI", "SAW", "SQUARE", "S&H"}, 1);
    addOption(d, "lfo1.key", "FOLLOWS KEY", "LFO 1", {}, 0, toggle);
    addOption(d, "lfo2.key", "FOLLOWS KEY", "LFO 2", {}, 0, toggle);
    addOption(d, "lfo1.reset", "KEY STARTS IT", "LFO 1", {}, 0, toggle);
    addOption(d, "lfo2.reset", "KEY STARTS IT", "LFO 2", {}, 0, toggle);
    addOption(d, "mode", "NOTES", "PLAY", {"DUO", "MONO"}, 0);
    addOption(d, "retrig", "ENVELOPES", "PLAY", {"EVERY KEY", "FIRST KEY"}, 0);
    addOption(d, "parts", "PARTS", "TUBES", {"AS DRAWN", "MATCHED"}, 1);
    addParam(d, "channel", "MIDI CHANNEL", "PLAY", 0.0f, 16.0f, 0.0f);
    addParam(d, "note", "NOTE", "PLAY", 0.0f, 127.0f, 48.0f);
    addParam(d, "velocity", "VELOCITY", "PLAY", 1.0f, 127.0f, 100.0f);
    addOption(d, "hit", "HIT", "PLAY", {}, 0, button);
    static constexpr const char* sockets[] = {"OSC 1", "OSC 2", "PULSE SUB FOLD", "RING AMP", "RING", "FILTER", "RESONANCE", "VCA", "MIXER", "OUTPUT", "RING IRON"};
    static constexpr float first[] = {0, 0, 2, 2, 1, 1, 2, 3, 10, 10, 14};
    char id[nameSize];
    for (int s = 0; s < 11; ++s) std::snprintf(id, sizeof id, "tube%d", s + 1), addParam(d, id, sockets[s], "SOCKET", 0.0f, 47.0f, first[s]);
    for (int s = 0; s < 11; ++s) std::snprintf(id, sizeof id, "parts%d", s + 1), addParam(d, id, sockets[s], "ITS PARTS", 0.0f, 1.0f, 0.0f);
    for (int s = 0; s < 11; ++s) std::snprintf(id, sizeof id, "warning%d", s + 1), addParam(d, id, sockets[s], "WARNING", 0.0f, 1.0f, 0.0f);
    for (int s = 0; s < 48; ++s) std::snprintf(id, sizeof id, "shelf%d", s), addParam(d, id, id, "SHELF", 0.0f, 1.0f, 0.0f);
    addOption(d, "morph.tubes", "TUBES HALF WAY", "A TO B", {"STAY A'S", "CHANGE"}, 1);
    addOption(d, "morph.b", "B IS SET", "A TO B", {}, 0, toggle);
    for (const int i : soundOf) {
        const ParamInfo of = d.params[i];
        ParamInfo& p = d.params[d.paramCount++];
        p = of;
        std::snprintf(p.id, sizeof p.id, "b.%.28s", of.id);
        std::snprintf(p.group, sizeof p.group, "B %.28s", of.group);
    }
    for (const char* m : {"out", "gate1", "gate2", "env1", "env2", "lfo1", "lfo2", "heat", "bulbs", "watts", "volts", "glow", "env3", "morph"}) addMeter(d, m, level);
}

}  // namespace valve
