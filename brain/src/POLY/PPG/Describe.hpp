#pragma once

/// @file Describe.hpp
/// @brief What the ppg cell says it is: its values and meters (the panel's test has them too), and where each value of
///        a program is, in the instrument's memory and in the 51 bytes it keeps a program in.
#include <array>
#include <cstdint>

#include "runtime/Cell.hpp"

namespace ppg {

/// @brief A value of a program: in memory at @c at it stands times @c times, in the bits above @c shift.
struct Field {
    const char *id, *label, *group;
    std::uint16_t at;
    std::uint8_t most, times, shift;
};
/// In the order the panel has them: the knobs, then the switches and choices of the DIGITAL and TUNING pages.
constexpr std::array<Field, 53> fields{{
    {"wave.osc", "WAVES-OSC", "WAVES", 0x112, 63, 2, 0},
    {"wave.sub", "WAVES-SUB", "WAVES", 0x126, 63, 2, 0},
    {"env1.waves", "ENV1 > WAVES", "WAVES", 0x115, 31, 4, 0},
    {"cutoff", "CUTOFF", "VCF", 0x113, 63, 2, 0},
    {"emphasis", "EMPHASIS", "VCF", 0x116, 15, 8, 0},
    {"env1.vcf", "ENV1 > VCF", "VCF", 0x114, 31, 4, 0},
    {"env2.vca", "ENV2 > VCA", "VCA", 0x117, 31, 4, 0},
    {"env1.a", "ATTACK", "ENV 1", 0x118, 15, 8, 0},
    {"env1.d", "DECAY", "ENV 1", 0x11A, 31, 4, 0},
    {"env1.s", "SUSTAIN", "ENV 1", 0x11C, 63, 2, 0},
    {"env1.r", "RELEASE", "ENV 1", 0x11E, 31, 4, 0},
    {"env2.a", "ATTACK", "ENV 2", 0x119, 15, 8, 0},
    {"env2.d", "DECAY", "ENV 2", 0x11B, 31, 4, 0},
    {"env2.s", "SUSTAIN", "ENV 2", 0x11D, 63, 2, 0},
    {"env2.r", "RELEASE", "ENV 2", 0x11F, 31, 4, 0},
    {"env3.a", "ATTACK", "ENV 3", 0x121, 15, 8, 0},
    {"env3.d", "DECAY", "ENV 3", 0x123, 31, 4, 0},
    {"env3.att", "ENV3 ATT", "ENV 3", 0x125, 31, 4, 0},
    {"lfo.delay", "DELAY", "LFO", 0x120, 15, 8, 0},
    {"lfo.shape", "WAVESHAPE", "LFO", 0x122, 3, 32, 0},
    {"lfo.rate", "RATE", "LFO", 0x110, 31, 4, 0},
    {"wheel", "MOD WHEEL", "LFO", 0x124, 31, 4, 0},
    {"uw", "UPPER WAVES", "WAVES", 0x5F, 1, 1, 5},
    {"sw", "SUB WAVES", "WAVES", 0x56, 3, 1, 0},
    {"kw", "KEY > WAVES", "KEY", 0x5D, 7, 1, 0},
    {"kf", "KEY > FILTER", "KEY", 0x52, 7, 1, 0},
    {"kl", "KEY > LOUDNESS", "KEY", 0x5C, 7, 1, 0},
    {"mw", "MOD > WAVES", "MOD", 0x5F, 1, 1, 3},
    {"mf", "MOD > FILTER", "MOD", 0x5E, 1, 1, 1},
    {"ml", "MOD > LOUDNESS", "MOD", 0x5E, 1, 1, 2},
    {"mo", "MOD > OSC", "MOD", 0x5E, 1, 1, 0},
    {"ms", "MOD > SUB", "MOD", 0x5F, 1, 1, 7},
    {"eo", "ENV3 > OSC", "ENV 3", 0x5E, 1, 1, 6},
    {"es", "ENV3 > SUB", "ENV 3", 0x5E, 1, 1, 7},
    {"tw", "TOUCH > WAVES", "TOUCH", 0x5F, 1, 1, 4},
    {"tf", "TOUCH > FILTER", "TOUCH", 0x5F, 1, 1, 2},
    {"tl", "TOUCH > LOUDNESS", "TOUCH", 0x5E, 1, 1, 4},
    {"tm", "TOUCH > MOD", "TOUCH", 0x5E, 1, 1, 5},
    {"vf", "VELOCITY > FILTER", "VELOCITY", 0x5F, 1, 1, 1},
    {"vl", "VELOCITY > LOUDNESS", "VELOCITY", 0x5F, 1, 1, 0},
    {"detu", "DETUNE", "TUNING", 0x57, 7, 1, 0},
    {"bd", "BENDER TO", "BENDER", 0x50, 7, 1, 0},
    {"bi", "BEND INTERVAL", "BENDER", 0x51, 3, 1, 0},
    {"table", "WAVETABLE", "WAVES", 0x42, 31, 1, 0},
    {"semi1", "SEMITONE 1", "TUNING", 0x60, 63, 4, 0},
    {"semi2", "SEMITONE 2", "TUNING", 0x61, 63, 4, 0},
    {"semi3", "SEMITONE 3", "TUNING", 0x62, 63, 4, 0},
    {"semi4", "SEMITONE 4", "TUNING", 0x63, 63, 4, 0},
    {"semi5", "SEMITONE 5", "TUNING", 0x64, 63, 4, 0},
    {"semi6", "SEMITONE 6", "TUNING", 0x65, 63, 4, 0},
    {"semi7", "SEMITONE 7", "TUNING", 0x66, 63, 4, 0},
    {"semi8", "SEMITONE 8", "TUNING", 0x67, 63, 4, 0},
    {"keys", "KEYB MODE", "PLAY", 0x2D, 3, 1, 0},
}};
constexpr int fieldCount = static_cast<int>(fields.size());

/// @brief The order, and the sizes in bits, the software packs a program in (its tables at C2A0 and C2FC): one after
///        the other from bit 15 on, the lowest first; the first byte has the wavetable in its lower five and the keyboard's mode above;
///        the second's seven lower ones are where the keyboard is split, which is not taken: the rest is in another program.
struct Packed {
    std::uint16_t at;
    std::uint8_t bits, times;
};
constexpr std::array<Packed, 39> packing{{
    {0x110, 5, 4}, {0x112, 6, 2}, {0x113, 6, 2}, {0x114, 5, 4}, {0x115, 5, 4}, {0x116, 4, 8}, {0x117, 5, 4}, {0x118, 4, 8},
    {0x119, 4, 8}, {0x11A, 5, 4}, {0x11B, 5, 4}, {0x11C, 6, 2}, {0x11D, 6, 2}, {0x11E, 5, 4}, {0x11F, 5, 4}, {0x120, 4, 8},
    {0x121, 4, 8}, {0x122, 2, 32}, {0x123, 5, 4}, {0x124, 5, 4}, {0x125, 5, 4}, {0x126, 6, 2}, {0x5F, 8, 1}, {0x5E, 8, 1},
    {0x52, 3, 1}, {0x5C, 3, 1}, {0x5D, 3, 1}, {0x57, 3, 1}, {0x56, 2, 1}, {0x50, 3, 1}, {0x51, 2, 1},
    {0x60, 6, 4}, {0x61, 6, 4}, {0x62, 6, 4}, {0x63, 6, 4}, {0x64, 6, 4}, {0x65, 6, 4}, {0x66, 6, 4}, {0x67, 6, 4},
}};

enum Own { oLevel, oBend, oWheel, oTouch, oTune, oSpread, ownCount };
constexpr int programFirst = ownCount, lateFirst = programFirst + fieldCount;
enum Late { lProgram = lateFirst, lOctave, lSpeed, lChannel, lNote, lVelocity, lHit, valueCount };
enum MeterId { mOut, mBusy, mVoice, mWave = mVoice + 8, mSub = mWave + 8, mCorner = mSub + 8, meterCount = mCorner + 8 };
enum TraceId { tOsc, tSub, tTable, traceCount = tTable + 4 };   ///< The loudest voice's two waves; the table's 64, sixteen in each.
static_assert(traceCount <= cell::maxTraces);
constexpr int tableField = 43, keysField = 52, soundCount = 100;
constexpr int startProgram = 0;

inline void describe(cell::Descriptor& d)
{
    using namespace cell;
    std::snprintf(d.name, sizeof d.name, "ppg");
    d.instances = 1;
    setCategory(d, "synth");
    setAudio(d, 0, 2, 0, 1);
    setMidi(d, midiNote | midiControl | midiChannelPressure | midiPitchBend, 0);
    addParam(d, "level", "LEVEL", "OUT", -24.0f, 24.0f, 0.0f);
    addParam(d, "bend", "BENDER", "PLAY", -1.0f, 1.0f, 0.0f);
    addParam(d, "mod", "MOD WHEEL", "PLAY", 0.0f, 1.0f, 0.0f);
    addParam(d, "touch", "TOUCH", "PLAY", 0.0f, 1.0f, 0.0f);
    addParam(d, "tune", "TUNE", "OUT", -100.0f, 100.0f, 0.0f);
    addParam(d, "spread", "STEREO", "OUT", 0.0f, 1.0f, 0.5f);
    for (int i = 0; i < fieldCount; ++i) addFollowing(d, fields[static_cast<std::size_t>(i)].id, fields[static_cast<std::size_t>(i)].label, fields[static_cast<std::size_t>(i)].group, fields[static_cast<std::size_t>(i)].most);
    addParam(d, "program", "PROGRAM", "PROGRAM", 0.0f, static_cast<float>(soundCount - 1), static_cast<float>(startProgram));
    addParam(d, "octave", "OCTAVE", "PLAY", -2.0f, 2.0f, 0.0f);
    addOption(d, "speed", "PROCESSOR", "OUT", {"1.5 MHZ", "3 MHZ", "6 MHZ"}, 0);
    addParam(d, "channel", "MIDI CHANNEL", "PLAY", 0.0f, 16.0f, 0.0f);
    addParam(d, "note", "NOTE", "PLAY", 0.0f, 127.0f, 48.0f);
    addParam(d, "velocity", "VELOCITY", "PLAY", 1.0f, 127.0f, 100.0f);
    addOption(d, "hit", "HIT", "PLAY", {}, 0, button);
    addMeter(d, "out", level);
    addMeter(d, "busy", level);
    for (const char* group : {"voice", "wave", "sub", "corner"})
        for (int v = 1; v <= 8; ++v) {
            char id[nameSize];
            std::snprintf(id, sizeof id, "%s%d", group, v);
            addMeter(d, id, level);
        }
}

}  // namespace ppg
