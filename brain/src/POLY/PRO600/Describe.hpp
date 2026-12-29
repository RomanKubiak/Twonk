#pragma once

/// @file Describe.hpp
/// @brief What the pro600 cell says it is: its values and meters (the panel's test has them too).
#include "runtime/Cell.hpp"

namespace p6 {

/// The values, in their order. Those before @c lateFirst are knobs, which the core can modulate.
enum Value {
    vCutoff, vReso, vEnvAmount, vPolyEnv, vPolyB, vLfoRate, vLfoAmount,
    vFreqA, vPwA, vFreqB, vFineB, vPwB, vMix, vNoise,
    vFa, vFd, vFs, vFr, vAa, vAd, vAs, vAr,
    vGlide, vTune, vVolume, vDetune, vSpread, vWidth, vVelFilter, vVelAmp, vWheel, vBendRange,
    lateFirst,
    vPolyFreq = lateFirst, vPolyPw, vPolyFilter, vLfoShape, vLfoFreq, vLfoPw, vLfoFilter,
    vSawA, vTriA, vPulseA, vSync, vSawB, vTriB, vPulseB, vLowB, vFixedB, vTrack,
    vMode, vArp, vArpRate, vArpOctaves, vArpHold, vChord,
    vChannel = vChord + 5, vNote, vVelocity, vHit, vPitchWheel, vModWheel, valueCount
};
/// @brief Whether value @p i is part of a sound, so of a program.
constexpr bool ofSound(int i) { return i != vTune && i != vBendRange && i < vChannel; }
enum MeterId { mOut, mLfo, mNote, mEnv = mNote + 6, mHeat = mEnv + 6, meterCount };

inline void describe(cell::Descriptor& d)
{
    using namespace cell;
    std::snprintf(d.name, sizeof d.name, "pro600");
    d.instances = 1;
    setCategory(d, "synth");
    setAudio(d, 0, 2, 0, 1);
    setMidi(d, midiNote | midiControl | midiPitchBend, 0);
    const auto knob = [&](const char* id, const char* label, const char* group, float def) { addParam(d, id, label, group, 0.0f, 1.0f, def); };
    const auto on = [&](const char* id, const char* label, const char* group, int def) { addOption(d, id, label, group, {}, def, toggle); };
    knob("cutoff", "CUTOFF", "FILTER", 0.6f);
    knob("reso", "RESONANCE", "FILTER", 0.15f);
    knob("env.amount", "ENV AMT", "FILTER", 0.35f);
    knob("poly.env", "FILT ENV", "POLY-MOD", 0.0f);
    knob("poly.b", "OSC B", "POLY-MOD", 0.0f);
    knob("lfo.rate", "FREQUENCY", "LFO-MOD", 0.68f);
    knob("lfo.amount", "INITIAL AMT", "LFO-MOD", 0.0f);
    addParam(d, "osca.freq", "FREQ", "OSCILLATOR A", -24.0f, 24.0f, 0.0f);
    knob("osca.pw", "PULSE WIDTH", "OSCILLATOR A", 0.5f);
    addParam(d, "oscb.freq", "FREQ", "OSCILLATOR B", -24.0f, 24.0f, 0.0f);
    addParam(d, "oscb.fine", "FINE", "OSCILLATOR B", -50.0f, 50.0f, 6.0f);
    knob("oscb.pw", "PULSE WIDTH", "OSCILLATOR B", 0.5f);
    knob("mix", "A < > B", "MIXER", 0.5f);
    knob("noise", "NOISE", "MIXER", 0.0f);
    static constexpr const char* names[] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
    static constexpr const char* idsF[] = {"fenv.a", "fenv.d", "fenv.s", "fenv.r"};
    static constexpr const char* idsA[] = {"aenv.a", "aenv.d", "aenv.s", "aenv.r"};
    static constexpr float first[] = {0.05f, 0.6f, 0.35f, 0.55f, 0.03f, 0.6f, 0.85f, 0.5f};
    for (int i = 0; i < 4; ++i) knob(idsF[i], names[i], "FILTER", first[i]);
    for (int i = 0; i < 4; ++i) knob(idsA[i], names[i], "AMPLIFIER", first[4 + i]);
    knob("glide", "GLIDE", "PLAY", 0.0f);
    addParam(d, "tune", "MASTER TUNE", "PLAY", -100.0f, 100.0f, 0.0f);
    addParam(d, "volume", "VOLUME", "PLAY", -30.0f, 12.0f, 0.0f);
    knob("detune", "DETUNE", "UNISON", 0.4f);
    knob("spread", "SPREAD", "VOICES", 0.2f);
    knob("width", "STEREO", "VOICES", 0.3f);
    knob("vel.filter", "TOUCH > FILTER", "PLAY", 0.2f);
    knob("vel.amp", "TOUCH > VOLUME", "PLAY", 0.4f);
    knob("wheel", "WHEEL > LFO", "PLAY", 0.4f);
    addParam(d, "bend", "BEND RANGE", "PLAY", 0.0f, 12.0f, 2.0f);
    on("poly.freq", "FREQ A", "POLY-MOD", 0);
    on("poly.pw", "PW A", "POLY-MOD", 0);
    on("poly.filter", "FILTER", "POLY-MOD", 0);
    addOption(d, "lfo.shape", "SHAPE", "LFO-MOD", {"TRI", "SQUARE", "SAW", "S&H"}, 0);
    on("lfo.freq", "FREQ A-B", "LFO-MOD", 1);
    on("lfo.pw", "PW A-B", "LFO-MOD", 0);
    on("lfo.filter", "FILTER", "LFO-MOD", 0);
    on("osca.saw", "SAW", "OSCILLATOR A", 1);
    on("osca.tri", "TRI", "OSCILLATOR A", 0);
    on("osca.pulse", "PULSE", "OSCILLATOR A", 0);
    on("osca.sync", "SYNC", "OSCILLATOR A", 0);
    on("oscb.saw", "SAW", "OSCILLATOR B", 1);
    on("oscb.tri", "TRI", "OSCILLATOR B", 0);
    on("oscb.pulse", "PULSE", "OSCILLATOR B", 0);
    on("oscb.low", "LO FREQ", "OSCILLATOR B", 0);
    on("oscb.fixed", "NO KEYS", "OSCILLATOR B", 0);
    addOption(d, "track", "KEYBOARD", "FILTER", {"OFF", "HALF", "FULL"}, 1);
    addOption(d, "mode", "VOICES", "PLAY", {"POLY", "UNISON", "CHORD"}, 0);
    addOption(d, "arp", "ARPEGGIATE", "PLAY", {"OFF", "UP", "UP-DOWN", "ASSIGN"}, 0);
    addOption(d, "arp.rate", "EVERY", "ARPEGGIATE", {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"}, 3);
    addOption(d, "arp.octaves", "OCTAVES", "ARPEGGIATE", {"1", "2", "3"}, 0);
    on("arp.hold", "HOLD", "ARPEGGIATE", 0);
    static constexpr const char* chord[] = {"chord1", "chord2", "chord3", "chord4", "chord5"};
    static constexpr float minor[] = {3.0f, 7.0f, 10.0f, 12.0f, 0.0f};
    for (int i = 0; i < 5; ++i) addParam(d, chord[i], "OVER THE KEY", "CHORD", -48.0f, 48.0f, minor[i]);
    addParam(d, "channel", "MIDI CHANNEL", "PLAY", 0.0f, 16.0f, 0.0f);
    addParam(d, "note", "NOTE", "PLAY", 0.0f, 127.0f, 48.0f);
    addParam(d, "velocity", "VELOCITY", "PLAY", 1.0f, 127.0f, 100.0f);
    addOption(d, "hit", "HIT", "PLAY", {}, 0, button);
    addParam(d, "wheel.pitch", "PITCH", "WHEELS", -1.0f, 1.0f, 0.0f);   // the panel's own two, beside the keyboard's
    knob("wheel.mod", "MOD", "WHEELS", 0.0f);
    for (const char* m : {"out", "lfo", "note1", "note2", "note3", "note4", "note5", "note6", "env1", "env2", "env3", "env4", "env5", "env6", "heat"}) addMeter(d, m, level);
}

}  // namespace p6
