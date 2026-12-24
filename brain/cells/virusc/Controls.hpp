#pragma once

/// @file Controls.hpp
/// @brief A Virus C's single program as Twonk's controls: which of its 256 bytes each is (two pages of 128, as MIDI
///        names them), its limits and how it reads. The names of the choices are gearmulator's (osirus, GPL-3.0).
#include <array>
#include <cstdint>

namespace virusc_cell {

constexpr int programs = 768, programSize = 256, bankSize = 128, banks = 6;   ///< The ROM's banks C to H.
constexpr std::size_t romPrograms = 0x50000;                                   ///< In the ROM: one after another.
constexpr int nameAt = 128 + 112, nameLength = 10;

/// @brief How a value reads.
enum class Show : std::uint8_t { number, one, sign, percent, bpm, list, shape, wave, wave3, lfo, pan, hold, note, swing, pulse, cutoff2, depth, damping };

struct Control {
    const char* id;
    const char* label;
    const char* group;
    std::uint8_t page, at, most;
    Show show = Show::number;
    const char* const* names = nullptr;
    std::uint8_t least = 0;   ///< The lowest the unit takes; a control's 0 is it.
};

namespace names {
inline constexpr const char* onOff[] = {"OFF", "ON"};
inline constexpr const char* sat[] = {"OFF", "LIGHT", "SOFT", "MIDDLE", "HARD", "DIGITAL", "SHAPER", "RECTIFIER", "BIT REDUCER", "RATE REDUCER", "RATE + KEY", "LOW PASS", "LOW + KEY", "HIGH PASS", "HIGH + KEY"};
inline constexpr const char* dist[] = {"OFF", "LIGHT", "SOFT", "MIDDLE", "HARD", "DIGITAL", "SHAPER", "RECTIFIER", "BIT REDUCER", "RATE REDUCER", "LOW PASS", "HIGH PASS"};
inline constexpr const char* filter1[] = {"LOW PASS", "HIGH PASS", "BAND PASS", "BAND STOP", "ANALOG 1 POLE", "ANALOG 2 POLE", "ANALOG 3 POLE", "ANALOG 4 POLE"};
inline constexpr const char* filter2[] = {"LOW PASS", "HIGH PASS", "BAND PASS", "BAND STOP"};
inline constexpr const char* routing[] = {"SERIAL 4", "SERIAL 6", "PARALLEL 4", "SPLIT"};
inline constexpr const char* poly[] = {"POLY", "MONO"};
inline constexpr const char* lfo3To[] = {"OSC 1", "OSC 1+2", "OSC 2", "PULSE 1", "PULSE 1+2", "PULSE 2"};
inline constexpr const char* keys[] = {"POLY", "MONO 1", "MONO 2", "MONO 3", "MONO 4", "HOLD"};
inline constexpr const char* unison[] = {"OFF", "TWIN", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16"};
inline constexpr const char* delay[] = {"OFF", "DELAY", "REVERB", "REVERB + FEEDBACK 1", "REVERB + FEEDBACK 2", "DELAY 2:1", "DELAY 4:3", "DELAY 4:1", "DELAY 8:7", "PATTERN 1+1", "PATTERN 2+1", "PATTERN 3+1", "PATTERN 4+1", "PATTERN 5+1", "PATTERN 2+3", "PATTERN 2+5", "PATTERN 3+2", "PATTERN 3+3", "PATTERN 3+4", "PATTERN 3+5", "PATTERN 4+3", "PATTERN 4+5", "PATTERN 5+2", "PATTERN 5+3", "PATTERN 5+4", "PATTERN 5+5", "PATTERN X+Y"};
inline constexpr const char* delayLfo[] = {"SINE", "TRIANGLE", "SAW", "SQUARE", "S+H", "S+GLIDE"};
inline constexpr const char* rooms[] = {"AMBIENCE", "SMALL ROOM", "LARGE ROOM", "HALL"};
inline constexpr const char* arp[] = {"OFF", "UP", "DOWN", "UP + DOWN", "AS PLAYED", "RANDOM", "CHORD"};
inline constexpr const char* clock[] = {"FREE", "1/64", "1/32", "1/16", "1/8", "1/4", "1/2", "3/64", "3/32", "3/16", "3/8", "1/24", "1/12", "1/6", "1/3", "2/3", "3/4", "1/1", "2/1", "4/1", "8/1", "16/1"};
inline constexpr const char* smooth[] = {"OFF", "ON", "AUTO", "NOTE"};
inline constexpr const char* bend[] = {"LINEAR", "EXPONENTIAL"};
inline constexpr const char* polarity[] = {"NEGATIVE", "POSITIVE"};
inline constexpr const char* fm[] = {"POS TRIANGLE", "TRIANGLE", "WAVE", "NOISE", "IN L", "IN L+R", "IN R", "AUX 1 L", "AUX 1 L+R", "AUX 1 R", "AUX 2 L", "AUX 2 L+R", "AUX 2 R"};
inline constexpr const char* phaser[] = {"1 STAGE", "2 STAGES", "3 STAGES", "4 STAGES", "5 STAGES", "6 STAGES"};
inline constexpr const char* sources[] = {"OFF", "PITCH BEND", "TOUCH", "MOD WHEEL", "BREATH", "CONTROL 3", "FOOT", "DATA", "BALANCE", "CONTROL 9", "EXPRESSION", "CONTROL 12", "CONTROL 13", "CONTROL 14", "CONTROL 15", "CONTROL 16", "HOLD PEDAL", "PORTA SWITCH", "SOST PEDAL", "AMP ENVELOPE", "FILTER ENVELOPE", "LFO 1", "LFO 2", "LFO 3", "VELOCITY ON", "VELOCITY OFF", "KEY", "RANDOM"};
inline constexpr const char* targets[] = {
    "OFF", "PATCH VOLUME", "CHANNEL VOLUME", "PAN", "TRANSPOSE", "PORTAMENTO", "OSC 1 SHAPE", "OSC 1 PULSE", "OSC 1 WAVE", "OSC 1 PITCH", "OSC 1 KEY", "OSC 2 SHAPE", "OSC 2 PULSE", "OSC 2 WAVE", "OSC 2 PITCH", "OSC 2 DETUNE",
    "OSC 2 FM", "OSC 2 ENV", "FM ENV", "OSC 2 KEY", "OSC BALANCE", "SUB VOLUME", "OSC VOLUME", "NOISE VOLUME", "CUTOFF", "CUTOFF 2", "RESONANCE 1", "RESONANCE 2", "FILTER 1 ENV", "FILTER 2 ENV", "FILTER 1 KEY", "FILTER 2 KEY",
    "FILTER BALANCE", "FILTER ATTACK", "FILTER DECAY", "FILTER SUSTAIN", "FILTER SLOPE", "FILTER RELEASE", "AMP ATTACK", "AMP DECAY", "AMP SUSTAIN", "AMP SLOPE", "AMP RELEASE", "LFO 1 RATE", "LFO 1 CONTOUR", "LFO 1 > OSC 1", "LFO 1 > OSC 2", "LFO 1 > PULSE",
    "LFO 1 > RESO", "LFO 1 > GAIN", "LFO 2 RATE", "LFO 2 CONTOUR", "LFO 2 > SHAPE", "LFO 2 > FM", "LFO 2 > CUTOFF", "LFO 2 > CUTOFF 2", "LFO 2 > PAN", "LFO 3 RATE", "LFO 3 AMOUNT", "UNISON DETUNE", "UNISON SPREAD", "UNISON LFO PHASE", "CHORUS MIX", "CHORUS RATE",
    "CHORUS DEPTH", "CHORUS DELAY", "CHORUS FEEDBACK", "EFFECT SEND", "DELAY TIME", "DELAY FEEDBACK", "DELAY RATE", "DELAY DEPTH", "SHAPE 1 VEL", "SHAPE 2 VEL", "PULSE VEL", "FM VEL", "FILTER 1 ENV VEL", "FILTER 2 ENV VEL", "RESO 1 VEL", "RESO 2 VEL",
    "AMP VEL", "PAN VEL", "SLOT 1 AMOUNT", "SLOT 2 AMOUNT 1", "SLOT 2 AMOUNT 2", "SLOT 3 AMOUNT 1", "SLOT 3 AMOUNT 2", "SLOT 3 AMOUNT 3", "OSC PHASE", "PUNCH", "RING MOD", "NOISE COLOUR", "DELAY COLOUR", "BASS BOOST", "BASS TUNE", "DISTORTION",
    "INPUT RING MOD", "OSC 3 VOLUME", "OSC 3 PITCH", "OSC 3 DETUNE", "LFO 1 ASSIGN", "LFO 2 ASSIGN", "PHASER MIX", "PHASER RATE", "PHASER DEPTH", "PHASER FREQUENCY", "PHASER FEEDBACK", "PHASER SPREAD", "REVERB DECAY", "REVERB DAMPING", "REVERB COLOUR", "REVERB PREDELAY",
    "REVERB FEEDBACK", "SECOND BALANCE", "ARP LENGTH", "ARP SWING", "ARP PATTERN", "EQ MID GAIN", "EQ MID FREQ", "EQ MID Q", "SLOT 4 AMOUNT", "SLOT 5 AMOUNT", "SLOT 6 AMOUNT"};
}  // namespace names

// The values a modulation of Twonk's can move first (firstShown of them), then the choices and the rarer ones.
inline constexpr Control controls[] = {
    {"osc1.shape", "SHAPE", "OSC 1", 0, 17, 127, Show::shape},
    {"osc1.pulse", "PULSE WIDTH", "OSC 1", 0, 18, 127, Show::pulse},
    {"osc2.shape", "SHAPE", "OSC 2", 0, 22, 127, Show::shape},
    {"osc2.pulse", "PULSE WIDTH", "OSC 2", 0, 23, 127, Show::pulse},
    {"osc2.semi", "SEMITONES", "OSC 2", 0, 25, 96, Show::sign, nullptr, 16},
    {"osc2.detune", "DETUNE", "OSC 2", 0, 26, 127},
    {"osc2.fm", "FM", "OSC 2", 0, 27, 127},
    {"osc3.volume", "VOLUME", "OSC 3", 1, 42, 127},
    {"osc3.semi", "SEMITONES", "OSC 3", 1, 43, 96, Show::sign, nullptr, 16},
    {"osc3.detune", "DETUNE", "OSC 3", 1, 44, 127},
    {"mix.balance", "OSC 1 / 2", "MIXER", 0, 33, 127, Show::sign},
    {"mix.sub", "SUB", "MIXER", 0, 34, 127},
    {"mix.osc", "OSC VOLUME", "MIXER", 0, 36, 127, Show::sign},
    {"mix.noise", "NOISE", "MIXER", 0, 37, 127},
    {"mix.ring", "RING MOD", "MIXER", 0, 38, 127},
    {"mix.colour", "NOISE COLOUR", "MIXER", 0, 39, 127, Show::sign},
    {"f1.cutoff", "CUTOFF", "FILTER 1", 0, 40, 127},
    {"f1.reso", "RESONANCE", "FILTER 1", 0, 42, 127},
    {"f1.env", "ENVELOPE", "FILTER 1", 0, 44, 127},
    {"f1.key", "BY KEY", "FILTER 1", 0, 46, 127, Show::sign},
    {"f2.cutoff", "CUTOFF", "FILTER 2", 0, 41, 127, Show::cutoff2},
    {"f2.reso", "RESONANCE", "FILTER 2", 0, 43, 127},
    {"f2.env", "ENVELOPE", "FILTER 2", 0, 45, 127},
    {"f2.key", "BY KEY", "FILTER 2", 0, 47, 127, Show::sign},
    {"filter.balance", "BALANCE", "FILTERS", 0, 48, 127, Show::sign},
    {"fe.a", "ATTACK", "FILTER ENV", 0, 54, 127},
    {"fe.d", "DECAY", "FILTER ENV", 0, 55, 127},
    {"fe.s", "SUSTAIN", "FILTER ENV", 0, 56, 127},
    {"fe.t", "SUSTAIN SLOPE", "FILTER ENV", 0, 57, 127, Show::hold},
    {"fe.r", "RELEASE", "FILTER ENV", 0, 58, 127},
    {"ae.a", "ATTACK", "AMP ENV", 0, 59, 127},
    {"ae.d", "DECAY", "AMP ENV", 0, 60, 127},
    {"ae.s", "SUSTAIN", "AMP ENV", 0, 61, 127},
    {"ae.t", "SUSTAIN SLOPE", "AMP ENV", 0, 62, 127, Show::hold},
    {"ae.r", "RELEASE", "AMP ENV", 0, 63, 127},
    {"lfo1.rate", "RATE", "LFO 1", 0, 67, 127},
    {"lfo1.osc1", "OSC 1 PITCH", "LFO 1", 0, 74, 127, Show::sign},
    {"lfo1.osc2", "OSC 2 PITCH", "LFO 1", 0, 75, 127, Show::sign},
    {"lfo1.pulse", "PULSE WIDTH", "LFO 1", 0, 76, 127, Show::sign},
    {"lfo2.rate", "RATE", "LFO 2", 0, 79, 127},
    {"lfo2.cut1", "CUTOFF 1", "LFO 2", 0, 88, 127, Show::sign},
    {"lfo2.cut2", "CUTOFF 2", "LFO 2", 0, 89, 127, Show::sign},
    {"lfo3.rate", "RATE", "LFO 3", 1, 7, 127},
    {"lfo3.amount", "AMOUNT", "LFO 3", 1, 12, 127},
    {"porta", "PORTAMENTO", "COMMON", 0, 5, 127},
    {"pan", "PAN", "COMMON", 0, 10, 127, Show::pan},
    {"uni.detune", "DETUNE", "UNISON", 0, 98, 127},
    {"uni.spread", "SPREAD", "UNISON", 0, 99, 127},
    {"cho.mix", "MIX", "CHORUS", 0, 105, 127},
    {"cho.rate", "RATE", "CHORUS", 0, 106, 127},
    {"dly.send", "SEND", "DELAY / REVERB", 0, 113, 127},
    {"dly.time", "TIME", "DELAY / REVERB", 0, 114, 127},
    {"dly.feedback", "FEEDBACK", "DELAY / REVERB", 0, 115, 127},
    {"dly.rate", "RATE / DECAY", "DELAY / REVERB", 0, 116, 127},
    {"pha.mix", "MIX", "PHASER", 1, 85, 127},
    {"pha.freq", "FREQUENCY", "PHASER", 1, 88, 127},
    {"dist.amount", "AMOUNT", "DISTORTION", 1, 101, 127},
    {"arp.length", "NOTE LENGTH", "ARPEGGIATOR", 1, 5, 127, Show::sign},
    {"arp.swing", "SWING", "ARPEGGIATOR", 1, 6, 127, Show::swing},
    // not modulated by Twonk
    {"osc1.wave", "WAVE", "OSC 1", 0, 19, 63, Show::wave},
    {"osc1.semi", "SEMITONES", "OSC 1", 0, 20, 96, Show::sign, nullptr, 16},
    {"osc1.key", "BY KEY", "OSC 1", 0, 21, 127, Show::sign},
    {"osc1.shape.vel", "SHAPE BY VEL", "OSC 1", 1, 47, 127, Show::sign},
    {"osc2.wave", "WAVE", "OSC 2", 0, 24, 63, Show::wave},
    {"osc2.sync", "SYNC TO 1", "OSC 2", 0, 28, 1, Show::list, names::onOff},
    {"osc2.env", "PITCH BY ENV", "OSC 2", 0, 29, 127, Show::sign},
    {"osc2.fm.env", "FM BY ENV", "OSC 2", 0, 30, 127, Show::sign},
    {"osc2.key", "BY KEY", "OSC 2", 0, 31, 127, Show::sign},
    {"osc2.shape.vel", "SHAPE BY VEL", "OSC 2", 1, 48, 127, Show::sign},
    {"fm.mode", "FM FROM", "OSC 2", 1, 34, 12, Show::list, names::fm},
    {"pulse.vel", "PULSE BY VEL", "OSCILLATORS", 1, 49, 127, Show::sign},
    {"fm.vel", "FM BY VEL", "OSCILLATORS", 1, 50, 127, Show::sign},
    {"phase", "START PHASE", "OSCILLATORS", 1, 35, 127},
    {"osc3.mode", "OSC 3", "OSC 3", 1, 41, 67, Show::wave3},
    {"f1.mode", "FILTER 1", "FILTER 1", 0, 51, 7, Show::list, names::filter1},
    {"f1.polarity", "ENV POLARITY", "FILTER 1", 1, 30, 1, Show::list, names::polarity},
    {"f1.env.vel", "ENV BY VEL", "FILTER 1", 1, 54, 127, Show::sign},
    {"f1.reso.vel", "RESO BY VEL", "FILTER 1", 1, 56, 127, Show::sign},
    {"f2.mode", "FILTER 2", "FILTER 2", 0, 52, 3, Show::list, names::filter2},
    {"f2.polarity", "ENV POLARITY", "FILTER 2", 1, 31, 1, Show::list, names::polarity},
    {"f2.env.vel", "ENV BY VEL", "FILTER 2", 1, 55, 127, Show::sign},
    {"f2.reso.vel", "RESO BY VEL", "FILTER 2", 1, 57, 127, Show::sign},
    {"f2.link", "CUTOFF 2 IS", "FILTER 2", 1, 32, 1, Show::list, names::onOff},
    {"filter.routing", "ROUTING", "FILTERS", 0, 53, 3, Show::list, names::routing},
    {"filter.sat", "SATURATION", "FILTERS", 0, 49, 14, Show::list, names::sat},
    {"filter.base", "KEY BASE", "FILTERS", 1, 33, 127, Show::note},
    {"lfo1.shape", "SHAPE", "LFO 1", 0, 68, 67, Show::lfo},
    {"lfo1.once", "ENVELOPE MODE", "LFO 1", 0, 69, 1, Show::list, names::onOff},
    {"lfo1.mode", "VOICES", "LFO 1", 0, 70, 1, Show::list, names::poly},
    {"lfo1.contour", "CONTOUR", "LFO 1", 0, 71, 127, Show::sign},
    {"lfo1.key", "BY KEY", "LFO 1", 0, 72, 127},
    {"lfo1.trigger", "TRIGGER PHASE", "LFO 1", 0, 73, 127},
    {"lfo1.reso", "RESONANCE", "LFO 1", 0, 77, 127, Show::sign},
    {"lfo1.gain", "FILTER GAIN", "LFO 1", 0, 78, 127, Show::sign},
    {"lfo1.clock", "CLOCK", "LFO 1", 1, 18, 21, Show::list, names::clock},
    {"lfo1.to", "ALSO MOVES", "LFO 1", 1, 79, 122, Show::list, names::targets},
    {"lfo1.to.amount", "BY", "LFO 1", 1, 80, 127, Show::sign},
    {"lfo2.shape", "SHAPE", "LFO 2", 0, 80, 67, Show::lfo},
    {"lfo2.once", "ENVELOPE MODE", "LFO 2", 0, 81, 1, Show::list, names::onOff},
    {"lfo2.mode", "VOICES", "LFO 2", 0, 82, 1, Show::list, names::poly},
    {"lfo2.contour", "CONTOUR", "LFO 2", 0, 83, 127, Show::sign},
    {"lfo2.key", "BY KEY", "LFO 2", 0, 84, 127},
    {"lfo2.trigger", "TRIGGER PHASE", "LFO 2", 0, 85, 127},
    {"lfo2.osc", "OSC SHAPE", "LFO 2", 0, 86, 127, Show::sign},
    {"lfo2.fm", "FM", "LFO 2", 0, 87, 127, Show::sign},
    {"lfo2.pan", "PAN", "LFO 2", 0, 90, 127, Show::sign},
    {"lfo2.clock", "CLOCK", "LFO 2", 1, 19, 21, Show::list, names::clock},
    {"lfo2.to", "ALSO MOVES", "LFO 2", 1, 81, 122, Show::list, names::targets},
    {"lfo2.to.amount", "BY", "LFO 2", 1, 82, 127, Show::sign},
    {"lfo3.shape", "SHAPE", "LFO 3", 1, 8, 67, Show::lfo},
    {"lfo3.mode", "VOICES", "LFO 3", 1, 9, 1, Show::list, names::poly},
    {"lfo3.key", "BY KEY", "LFO 3", 1, 10, 127},
    {"lfo3.to", "MOVES", "LFO 3", 1, 11, 5, Show::list, names::lfo3To},
    {"lfo3.fade", "FADE IN", "LFO 3", 1, 13, 127},
    {"lfo3.clock", "CLOCK", "LFO 3", 1, 21, 21, Show::list, names::clock},
    {"volume", "PATCH VOLUME", "COMMON", 0, 91, 127},
    {"transpose", "TRANSPOSE", "COMMON", 0, 93, 127, Show::sign},
    {"keymode", "KEY MODE", "COMMON", 0, 94, 5, Show::list, names::keys},
    {"tempo", "TEMPO", "COMMON", 1, 16, 127, Show::bpm},
    {"smooth", "SMOOTHING", "COMMON", 1, 25, 3, Show::list, names::smooth},
    {"bend.up", "BEND UP", "COMMON", 1, 26, 127, Show::sign},
    {"bend.down", "BEND DOWN", "COMMON", 1, 27, 127, Show::sign},
    {"bend.scale", "BEND SCALE", "COMMON", 1, 28, 1, Show::list, names::bend},
    {"amp.vel", "VOLUME BY VEL", "COMMON", 1, 60, 127, Show::sign},
    {"pan.vel", "PAN BY VEL", "COMMON", 1, 61, 127, Show::sign},
    {"punch", "PUNCH", "COMMON", 1, 36, 127},
    {"uni.voices", "VOICES", "UNISON", 0, 97, 15, Show::list, names::unison},
    {"uni.phase", "LFO PHASE", "UNISON", 0, 100, 127, Show::sign},
    {"cho.depth", "DEPTH", "CHORUS", 0, 107, 127},
    {"cho.delay", "DELAY", "CHORUS", 0, 108, 127},
    {"cho.feedback", "FEEDBACK", "CHORUS", 0, 109, 127, Show::sign},
    {"cho.shape", "LFO SHAPE", "CHORUS", 0, 110, 67, Show::lfo},
    {"dly.mode", "MODE", "DELAY / REVERB", 0, 112, 26, Show::list, names::delay},
    {"dly.depth", "DEPTH / ROOM", "DELAY / REVERB", 0, 117, 127, Show::depth},
    {"dly.damping", "LFO / DAMPING", "DELAY / REVERB", 0, 118, 127, Show::damping},
    {"dly.colour", "COLOUR", "DELAY / REVERB", 0, 119, 127, Show::sign},
    {"dly.clock", "CLOCK", "DELAY / REVERB", 1, 20, 16, Show::list, names::clock},
    {"pha.mode", "STAGES", "PHASER", 1, 84, 5, Show::list, names::phaser},
    {"pha.rate", "RATE", "PHASER", 1, 86, 127},
    {"pha.depth", "DEPTH", "PHASER", 1, 87, 127},
    {"pha.feedback", "FEEDBACK", "PHASER", 1, 89, 127, Show::sign},
    {"pha.spread", "SPREAD", "PHASER", 1, 90, 127},
    {"dist.curve", "CURVE", "DISTORTION", 1, 100, 11, Show::list, names::dist},
    {"bass", "INTENSITY", "ANALOG BOOST", 1, 97, 127},
    {"bass.tune", "TUNE", "ANALOG BOOST", 1, 98, 127},
    {"eq.low.freq", "LOW FREQ", "EQUALIZER", 1, 45, 127},
    {"eq.low", "LOW GAIN", "EQUALIZER", 1, 95, 127, Show::sign},
    {"eq.mid.freq", "MID FREQ", "EQUALIZER", 1, 93, 127},
    {"eq.mid", "MID GAIN", "EQUALIZER", 1, 92, 127, Show::sign},
    {"eq.mid.q", "MID Q", "EQUALIZER", 1, 94, 127},
    {"eq.high.freq", "HIGH FREQ", "EQUALIZER", 1, 46, 127},
    {"eq.high", "HIGH GAIN", "EQUALIZER", 1, 96, 127, Show::sign},
    {"arp.mode", "MODE", "ARPEGGIATOR", 1, 1, 6, Show::list, names::arp},
    {"arp.pattern", "PATTERN", "ARPEGGIATOR", 1, 2, 63, Show::one},
    {"arp.range", "OCTAVES", "ARPEGGIATOR", 1, 3, 3, Show::one},
    {"arp.hold", "HOLD", "ARPEGGIATOR", 1, 4, 1, Show::list, names::onOff},
    {"arp.clock", "CLOCK", "ARPEGGIATOR", 1, 17, 16, Show::list, names::clock + 1, 1},
    {"m1.from", "SOURCE", "MATRIX 1", 1, 64, 27, Show::list, names::sources},
    {"m1.to1", "TARGET", "MATRIX 1", 1, 65, 122, Show::list, names::targets},
    {"m1.by1", "AMOUNT", "MATRIX 1", 1, 66, 127, Show::sign},
    {"m2.from", "SOURCE", "MATRIX 2", 1, 67, 27, Show::list, names::sources},
    {"m2.to1", "TARGET 1", "MATRIX 2", 1, 68, 122, Show::list, names::targets},
    {"m2.by1", "AMOUNT 1", "MATRIX 2", 1, 69, 127, Show::sign},
    {"m2.to2", "TARGET 2", "MATRIX 2", 1, 70, 122, Show::list, names::targets},
    {"m2.by2", "AMOUNT 2", "MATRIX 2", 1, 71, 127, Show::sign},
    {"m3.from", "SOURCE", "MATRIX 3", 1, 72, 27, Show::list, names::sources},
    {"m3.to1", "TARGET 1", "MATRIX 3", 1, 73, 122, Show::list, names::targets},
    {"m3.by1", "AMOUNT 1", "MATRIX 3", 1, 74, 127, Show::sign},
    {"m3.to2", "TARGET 2", "MATRIX 3", 1, 75, 122, Show::list, names::targets},
    {"m3.by2", "AMOUNT 2", "MATRIX 3", 1, 76, 127, Show::sign},
    {"m3.to3", "TARGET 3", "MATRIX 3", 1, 77, 122, Show::list, names::targets},
    {"m3.by3", "AMOUNT 3", "MATRIX 3", 1, 78, 127, Show::sign},
    {"m4.from", "SOURCE", "MATRIX 4", 1, 103, 27, Show::list, names::sources},
    {"m4.to1", "TARGET", "MATRIX 4", 1, 104, 122, Show::list, names::targets},
    {"m4.by1", "AMOUNT", "MATRIX 4", 1, 105, 127, Show::sign},
    {"m5.from", "SOURCE", "MATRIX 5", 1, 106, 27, Show::list, names::sources},
    {"m5.to1", "TARGET", "MATRIX 5", 1, 107, 122, Show::list, names::targets},
    {"m5.by1", "AMOUNT", "MATRIX 5", 1, 108, 127, Show::sign},
    {"m6.from", "SOURCE", "MATRIX 6", 1, 109, 27, Show::list, names::sources},
    {"m6.to1", "TARGET", "MATRIX 6", 1, 110, 122, Show::list, names::targets},
    {"m6.by1", "AMOUNT", "MATRIX 6", 1, 111, 127, Show::sign},
};
constexpr int controlCount = static_cast<int>(std::size(controls)), firstShown = 59;

/// @brief The control that is byte @p at of page @p page, -1 for none.
constexpr int indexOf(int page, int at)
{
    for (int i = 0; i < controlCount; ++i)
        if (controls[i].page == page && controls[i].at == at) return i;
    return -1;
}
constexpr bool onceEach()
{
    for (int i = 0; i < controlCount; ++i)
        if (indexOf(controls[i].page, controls[i].at) != i) return false;
    return true;
}
static_assert(onceEach());
constexpr int byteOf(const Control& c) { return c.page * 128 + c.at; }
constexpr int delayModeAt = 112, arpModeAt = 128 + 1, linkAt = 128 + 32;
constexpr bool isReverb(int mode) { return mode >= 2 && mode <= 4; }

// the cell's values: its own that a hand moves, the program's, the rest of its own
enum OwnFirst { oLevel, oBend, oWheel, oTouch, oSpare, programFirst = oSpare };
constexpr int lateFirst = programFirst + controlCount;
enum OwnLate { lProgram, lChannel, lNote, lVelocity, lHit, lKeys, lClock, lateCount };
constexpr int valueCount = lateFirst + lateCount;
static_assert(controls[firstShown].at == 19 && programFirst + firstShown <= 64, "as many as Twonk can modulate");

}  // namespace virusc_cell
