#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>

/// @file Controls.hpp
/// @brief The QuadraVerb Plus's controls (firmware v2.03): where each stands in the edit buffer, how it
///        reads, and on which page of which block the firmware takes it in each configuration.
///
/// The firmware keeps the program being edited in one stretch of its memory from 0300h. MIDI editing names
/// a value by function (the block's key) and page, and a value goes in just as it stands in memory; which
/// page a value is on depends on the configuration and on the type picked in the block. All of it was read
/// off the running firmware (scripture/brain/cells/quadraverb.md).
namespace quad {

constexpr int blockAt = 0x300, blockSize = 0xA8;   ///< The edit buffer, and the eight taps' five bytes each after it
constexpr int configAt = 0x44, reverbTypeAt = 0x32, delayTypeAt = 0x27, pitchModeAt = 0x1A, directAt = 0x45, tapAt = 0x69;
constexpr int programs = 90;
constexpr int storeAt = 0x4E00;                    ///< The stored programs, 128 bytes each, the name at 6Ah

enum Function : std::uint8_t { fnReverb = 1, fnDelay = 2, fnPitch = 3, fnEq = 4, fnConfig = 7, fnMix = 8, fnMod = 9 };
enum Config { cfgQuad, cfgLezlie, cfgGraphic, cfgFiveBand, cfgThreeBand, cfgRing, cfgResonator, cfgSampling, configCount };

/// @brief How a value reads.
enum class Show : std::uint8_t {
    number, one, percent, about, hertz, gain, octaves, millis, below, semis, seconds, rotor, graphic, balance, onOff,
    reverbType, delayType, pitchMode, wave, prePost, reverbIn1, reverbIn2, direct, speed, resoGate, sampleMode, sampleMidi, source, target
};

struct Control {
    const char *id, *label, *group;
    std::uint16_t at;       ///< in the edit buffer
    std::uint8_t bytes;     ///< 1, or 2: the high one first
    std::uint16_t max;
    Show show;
};

// The cell's own values first (they are not the firmware's), then the firmware's; what is worth modulating
// lies within the first 64 (cell::modParams).
enum Own { oInput, oOutput, oMix, oLevel, oBend, oWheel, oTouch, ownFirst };
enum Late { lProgram, lConfig, lDry, lHiss, lPower, lNote, lVelocity, lHit, lRecord, lStop, lateCount };

#define TAP(n) {"tap" #n ".time", "TAP " #n " TIME", "DELAY", 0x80 + 5 * (n - 1), 2, 1500, Show::millis}
#define TAP_REST(n) \
    {"tap" #n ".volume", "TAP " #n " VOL", "DELAY", 0x82 + 5 * (n - 1), 1, 99, Show::number}, \
    {"tap" #n ".pan", "TAP " #n " PAN", "DELAY", 0x83 + 5 * (n - 1), 1, 198, Show::balance}, \
    {"tap" #n ".feedback", "TAP " #n " FBK", "DELAY", 0x84 + 5 * (n - 1), 1, 99, Show::percent}
#define MOD(n) \
    {"mod" #n ".source", "MOD " #n " FROM", "MOD", 0x50 + 3 * (n - 1), 1, 125, Show::source}, \
    {"mod" #n ".target", "MOD " #n " TO", "MOD", 0x51 + 3 * (n - 1), 1, 68, Show::target}, \
    {"mod" #n ".amount", "MOD " #n " AMT", "MOD", 0x52 + 3 * (n - 1), 1, 198, Show::about}

inline constexpr Control controls[] = {
    {"rev.decay", "DECAY", "REVERB", 0x39, 1, 99, Show::number},
    {"rev.predelay", "PREDELAY", "REVERB", 0x37, 1, 140, Show::millis},
    {"rev.premix", "PRE / POST", "REVERB", 0x38, 1, 198, Show::balance},
    {"rev.inmix", "INPUT 1 / 2", "REVERB", 0x36, 1, 198, Show::balance},
    {"rev.diffusion", "DIFFUSION", "REVERB", 0x3A, 1, 8, Show::one},
    {"rev.density", "DENSITY", "REVERB", 0x3D, 1, 8, Show::one},
    {"rev.low", "LOW DECAY", "REVERB", 0x3B, 1, 60, Show::below},
    {"rev.high", "HIGH DECAY", "REVERB", 0x3C, 1, 60, Show::below},
    {"rev.hold", "GATE HOLD", "REVERB", 0x3F, 1, 99, Show::number},
    {"rev.release", "GATE RELEASE", "REVERB", 0x40, 1, 99, Show::number},
    {"rev.gated", "GATED LEVEL", "REVERB", 0x41, 1, 99, Show::percent},
    {"dly.inmix", "INPUT MIX", "DELAY", 0x29, 1, 198, Show::balance},
    {"dly.time", "TIME L", "DELAY", 0x2A, 2, 1500, Show::millis},
    {"dly.feedback", "FEEDBACK L", "DELAY", 0x2C, 1, 99, Show::percent},
    {"dly.time.r", "TIME R", "DELAY", 0x2D, 2, 750, Show::millis},
    {"dly.feedback.r", "FEEDBACK R", "DELAY", 0x2F, 1, 99, Show::percent},
    {"dly.master", "MASTER FBK", "DELAY", 0x68, 1, 99, Show::percent},
    {"pch.speed", "LFO SPEED", "PITCH", 0x1D, 1, 98, Show::one},
    {"pch.depth", "LFO DEPTH", "PITCH", 0x1E, 1, 98, Show::one},
    {"pch.feedback", "FEEDBACK", "PITCH", 0x20, 1, 99, Show::percent},
    {"pch.detune", "DETUNE", "PITCH", 0x21, 1, 198, Show::about},
    {"lez.stereo", "SEPARATION", "LEZLIE", 0x22, 1, 99, Show::number},
    {"lez.high", "HIGH ROTOR", "LEZLIE", 0x0D, 1, 26, Show::rotor},
    {"lez.motor", "MOTOR", "LEZLIE", 0x23, 1, 1, Show::onOff},
    {"lez.speed", "SPEED", "LEZLIE", 0x24, 1, 1, Show::speed},
    {"ring.shift", "SPECTRUM", "RING", 0x42, 2, 300, Show::hertz},
    {"ring.out", "OUT DOWN / UP", "RING", 0x78, 1, 198, Show::balance},
    {"ring.fx", "FX DOWN / UP", "RING", 0x79, 1, 198, Show::balance},
    {"res.decay", "DECAY", "RESONATOR", 0x1E, 1, 99, Show::number},
    {"res.1", "TUNE 1", "RESONATOR", 0x4B, 1, 60, Show::semis},
    {"res.2", "TUNE 2", "RESONATOR", 0x4C, 1, 60, Show::semis},
    {"res.3", "TUNE 3", "RESONATOR", 0x4D, 1, 60, Show::semis},
    {"res.4", "TUNE 4", "RESONATOR", 0x4E, 1, 60, Show::semis},
    {"res.5", "TUNE 5", "RESONATOR", 0x4F, 1, 60, Show::semis},
    {"mix.effects", "EFFECTS", "MIX", 0x47, 1, 99, Show::number},
    {"mix.eq", "EQ OUT", "MIX", 0x46, 1, 99, Show::number},
    {"mix.pitch", "PITCH OUT", "MIX", 0x48, 1, 99, Show::number},
    {"mix.delay", "DELAY OUT", "MIX", 0x49, 1, 99, Show::number},
    {"mix.reverb", "REVERB OUT", "MIX", 0x4A, 1, 99, Show::number},
    {"mix.direct", "DIRECT", "MIX", 0x46, 1, 99, Show::number},   // where there is no EQ, its level is the direct signal's
    {"mix.depth", "PAN DEPTH", "MIX", 0x7B, 1, 99, Show::number},
    {"mix.speed", "PAN SPEED", "MIX", 0x7A, 1, 98, Show::one},
    {"eq.low.freq", "LOW FREQ", "EQ", 0x00, 2, 999, Show::hertz},
    {"eq.low.gain", "LOW GAIN", "EQ", 0x02, 2, 560, Show::gain},
    {"eq.mid.freq", "MID FREQ", "EQ", 0x04, 2, 9999, Show::hertz},
    {"eq.mid.width", "MID WIDTH", "EQ", 0x06, 1, 255, Show::octaves},
    {"eq.mid.gain", "MID GAIN", "EQ", 0x07, 2, 560, Show::gain},
    {"eq.high.freq", "HIGH FREQ", "EQ", 0x09, 2, 18000, Show::hertz},
    {"eq.high.gain", "HIGH GAIN", "EQ", 0x0B, 2, 560, Show::gain},
    TAP(1), TAP(2), TAP(3), TAP(4), TAP(5), TAP(6), TAP(7), TAP(8),
    // from here on the core cannot modulate them
    {"eq.lomid.freq", "LO-MID FREQ", "EQ", 0x0E, 2, 500, Show::hertz},
    {"eq.lomid.width", "LO-MID WIDTH", "EQ", 0x10, 1, 255, Show::octaves},
    {"eq.lomid.gain", "LO-MID GAIN", "EQ", 0x11, 2, 560, Show::gain},
    {"eq.himid.freq", "HI-MID FREQ", "EQ", 0x13, 2, 18000, Show::hertz},
    {"eq.himid.width", "HI-MID WIDTH", "EQ", 0x15, 1, 255, Show::octaves},
    {"eq.himid.gain", "HI-MID GAIN", "EQ", 0x16, 2, 560, Show::gain},
    {"geq.16", "16 HZ", "GRAPHIC", 0x01, 1, 28, Show::graphic},
    {"geq.32", "32 HZ", "GRAPHIC", 0x02, 1, 28, Show::graphic},
    {"geq.62", "62 HZ", "GRAPHIC", 0x03, 1, 28, Show::graphic},
    {"geq.126", "126 HZ", "GRAPHIC", 0x04, 1, 28, Show::graphic},
    {"geq.250", "250 HZ", "GRAPHIC", 0x05, 1, 28, Show::graphic},
    {"geq.500", "500 HZ", "GRAPHIC", 0x06, 1, 28, Show::graphic},
    {"geq.1k", "1 KHZ", "GRAPHIC", 0x07, 1, 28, Show::graphic},
    {"geq.2k", "2 KHZ", "GRAPHIC", 0x08, 1, 28, Show::graphic},
    {"geq.4k", "4 KHZ", "GRAPHIC", 0x09, 1, 28, Show::graphic},
    {"geq.8k", "8 KHZ", "GRAPHIC", 0x0A, 1, 28, Show::graphic},
    {"geq.16k", "16 KHZ", "GRAPHIC", 0x0B, 1, 28, Show::graphic},
    {"rev.type", "TYPE", "REVERB", 0x32, 1, 4, Show::reverbType},
    {"rev.in1", "INPUT 1", "REVERB", 0x34, 1, 3, Show::reverbIn1},
    {"rev.in2", "INPUT 2", "REVERB", 0x35, 1, 1, Show::reverbIn2},
    {"rev.gate", "GATE", "REVERB", 0x3E, 1, 1, Show::onOff},
    {"dly.type", "TYPE", "DELAY", 0x27, 1, 3, Show::delayType},
    {"dly.in", "INPUT", "DELAY", 0x28, 1, 1, Show::prePost},
    {"pch.mode", "MODE", "PITCH", 0x1A, 1, 5, Show::pitchMode},
    {"pch.chorus", "REVERB CHORUS", "PITCH", 0x1A, 1, 1, Show::onOff},
    {"pch.in", "INPUT", "PITCH", 0x1B, 1, 1, Show::prePost},
    {"pch.wave", "WAVE", "PITCH", 0x1C, 1, 1, Show::wave},
    {"pch.trigger", "TRIGGER", "PITCH", 0x25, 1, 1, Show::onOff},
    {"res.gate", "GATE", "RESONATOR", 0x25, 1, 1, Show::resoGate},
    {"mix.source", "DIRECT FROM", "MIX", 0x45, 1, 3, Show::direct},
    {"smp.mode", "PLAYBACK", "SAMPLING", 0x1F, 1, 2, Show::sampleMode},
    {"smp.start", "START", "SAMPLING", 0x18, 1, 150, Show::seconds},
    {"smp.length", "LENGTH", "SAMPLING", 0x19, 1, 155, Show::seconds},
    {"smp.audio", "AUDIO TRIG", "SAMPLING", 0x23, 1, 1, Show::onOff},
    {"smp.midi", "MIDI TRIG", "SAMPLING", 0x24, 1, 2, Show::sampleMidi},
    {"smp.low", "LOWEST KEY", "SAMPLING", 0x30, 1, 127, Show::number},
    {"smp.base", "BASE KEY", "SAMPLING", 0x26, 1, 127, Show::number},
    {"smp.high", "HIGHEST KEY", "SAMPLING", 0x31, 1, 127, Show::number},
    TAP_REST(1), TAP_REST(2), TAP_REST(3), TAP_REST(4), TAP_REST(5), TAP_REST(6), TAP_REST(7), TAP_REST(8),
    MOD(1), MOD(2), MOD(3), MOD(4), MOD(5), MOD(6), MOD(7), MOD(8),
};
#undef TAP
#undef TAP_REST
#undef MOD
constexpr int controlCount = static_cast<int>(std::size(controls));
constexpr int lateFirst = ownFirst + controlCount;
constexpr int valueCount = lateFirst + lateCount;

constexpr bool same(const char* a, const char* b)
{
    while (*a && *a == *b) ++a, ++b;
    return *a == *b;
}
constexpr int find(const char* id)
{
    for (int i = 0; i < controlCount; ++i)
        if (same(controls[i].id, id)) return i;
    return -1;
}

/// @brief Where MIDI editing finds a control as things stand: a function's page; for a tap's, the tap first.
struct Place {
    std::int16_t control;
    std::uint8_t function, page, tap;   ///< tap: 0, or 1-8
};
struct Places {
    std::array<Place, 128> list{};
    int count = 0;
};

/// @brief What decides which pages there are.
struct Shape {
    int config = 0, reverb = 0, delay = 0, pitch = 0, direct = 0;
    bool operator==(const Shape& o) const
    {
        return config == o.config && reverb == o.reverb && delay == o.delay && pitch == o.pitch && direct == o.direct;
    }
};

/// @brief Every control the firmware shows in @p s, block by block, page by page.
inline void place(const Shape& s, Places& to)
{
    to.count = 0;
    int page = 0;
    std::uint8_t function = 0;
    const auto open = [&](std::uint8_t f) { function = f, page = 0; };
    const auto putAt = [&](int control, int at, int tap) {
        if (control >= 0 && to.count < static_cast<int>(to.list.size()))
            to.list[static_cast<std::size_t>(to.count++)] = {static_cast<std::int16_t>(control), function, static_cast<std::uint8_t>(at),
                                                              static_cast<std::uint8_t>(tap)};
    };
    const auto put = [&](const char* id) { putAt(find(id), page++, 0); };
    const int c = s.config;
    const bool pitchBlock = c == cfgQuad || c == cfgFiveBand, panning = pitchBlock && s.direct >= 2;

    if (c != cfgGraphic && c != cfgFiveBand && c != cfgSampling) {
        open(fnReverb);
        put("rev.type"), put("rev.in1");
        if (c != cfgThreeBand) put("rev.in2"), put("rev.inmix");
        put("rev.predelay"), put("rev.premix"), put("rev.decay"), put("rev.diffusion");
        if (s.reverb != 3) put("rev.density");   // a hall has none
        put("rev.low"), put("rev.high");
        if (s.reverb != 4) put("rev.gate"), put("rev.hold"), put("rev.release"), put("rev.gated");   // nor a reverse a gate
    }
    if (c == cfgSampling) {
        open(fnDelay);
        for (const char* id : {"smp.mode", "smp.start", "smp.length", "smp.audio", "smp.midi", "smp.low", "smp.base", "smp.high"}) put(id);
    } else if (c != cfgThreeBand) {
        open(fnDelay);
        put("dly.type");
        if (pitchBlock || c == cfgGraphic) put("dly.in");
        if (c != cfgGraphic) put("dly.inmix");
        if (c == cfgFiveBand && s.delay == 3) {
            const int number = page++;   // TAP NUMBER: which one the next four pages are
            for (int t = 1; t <= 8; ++t) {
                char id[16];
                int at = number + 1;
                for (const char* what : {"time", "volume", "pan", "feedback"}) {
                    std::snprintf(id, sizeof id, "tap%d.%s", t, what);
                    putAt(find(id), at++, t);
                }
            }
            page = number + 5;
            put("dly.master");
        } else {
            put("dly.time"), put("dly.feedback");
            if (s.delay == 1) put("dly.time.r"), put("dly.feedback.r");
        }
    }
    open(fnPitch);
    if (pitchBlock) {
        put("pch.mode"), put("pch.in");
        if (s.pitch <= 1) put("pch.wave");
        if (s.pitch == 4) put("pch.detune");
        else put("pch.speed"), put("pch.depth");
        if (s.pitch <= 3) put("pch.feedback");
        if (s.pitch == 2 || s.pitch == 3) put("pch.trigger");
    } else if (c == cfgLezlie) put("lez.stereo"), put("lez.motor"), put("lez.speed");
    else if (c == cfgThreeBand) {
        put("pch.chorus");
        if (s.pitch >= 1) put("pch.wave"), put("pch.speed"), put("pch.depth");
    } else if (c == cfgRing) put("ring.shift"), put("ring.out"), put("ring.fx");
    else if (c == cfgResonator)
        for (const char* id : {"res.gate", "res.decay", "res.1", "res.2", "res.3", "res.4", "res.5"}) put(id);

    open(fnEq);
    if (c == cfgQuad || c == cfgThreeBand || c == cfgFiveBand) {
        put("eq.low.freq"), put("eq.low.gain");
        if (c == cfgFiveBand) put("eq.lomid.freq"), put("eq.lomid.width"), put("eq.lomid.gain");
        put("eq.mid.freq"), put("eq.mid.width"), put("eq.mid.gain");
        if (c == cfgFiveBand) put("eq.himid.freq"), put("eq.himid.width"), put("eq.himid.gain");
        put("eq.high.freq"), put("eq.high.gain");
    } else if (c == cfgLezlie) put("lez.high");
    else if (c == cfgGraphic)
        for (const char* id : {"geq.16", "geq.32", "geq.62", "geq.126", "geq.250", "geq.500", "geq.1k", "geq.2k", "geq.4k", "geq.8k", "geq.16k"}) put(id);

    open(fnMix);
    if (pitchBlock || c == cfgThreeBand) put("mix.source");
    const bool preEq = (pitchBlock || c == cfgThreeBand) && s.direct == 0;   // the direct signal then has a level, the EQ's, and comes first
    if (preEq) put("mix.eq");
    if (c != cfgSampling) put("mix.effects");
    if (preEq) {
    } else if (c == cfgRing || c == cfgResonator || c == cfgSampling) put("mix.direct");
    else if (c != cfgLezlie) put("mix.eq");
    if (c != cfgGraphic && c != cfgThreeBand) put("mix.pitch");   // the LEZLIE's, the RING's, the RESONATOR's, the sample's
    if (c != cfgThreeBand && c != cfgSampling) put("mix.delay");
    if (c != cfgGraphic && c != cfgFiveBand && c != cfgSampling) put("mix.reverb");
    if (panning) put("mix.depth"), put("mix.speed");

    if (c != cfgSampling) {
        open(fnMod);
        for (int i = find("mod1.source"), n = 0; n < 24; ++n) putAt(i + n, page++, 0);
    }
}

/// @brief The longest delay the memory left by the configuration allows; for two of them, each.
constexpr int longest(int config, int delayType)
{
    const bool one = delayType == 0;
    if (config == cfgGraphic || config == cfgFiveBand) return one ? 1500 : 750;
    if (config == cfgResonator) return one ? 720 : 320;
    return one ? 800 : 400;
}

// --- how they read

/// @brief The modulation targets there are in @p s, sixteen numbers to a block: @p raw's name, null for one
///        that is not there.
inline const char* targetName(const Shape& s, int raw)
{
    using List = std::initializer_list<const char*>;
    const int c = s.config, i = raw & 15;
    const auto of = [i](List names) { return i < static_cast<int>(names.size()) ? names.begin()[i] : nullptr; };
    const bool pitchBlock = c == cfgQuad || c == cfgFiveBand;
    switch (raw >> 4) {
    case 0:
        if (c == cfgGraphic || c == cfgFiveBand) return nullptr;
        if (s.reverb == 3) return of({"REV IN MIX", "REV PREDELAY", "REV PRE/POST", "REV DECAY", "REV DIFFUSION", "REV LOW", "REV HIGH"});
        return of({"REV IN MIX", "REV PREDELAY", "REV PRE/POST", "REV DECAY", "REV DIFFUSION", "REV DENSITY", "REV LOW", "REV HIGH"});
    case 1: {
        if (c == cfgThreeBand) return nullptr;
        if (c == cfgFiveBand && s.delay == 3)
            return of({"DLY IN MIX", "TAP 1 TIME", "TAP 2 TIME", "TAP 3 TIME", "TAP 4 TIME", "TAP 5 TIME", "TAP 6 TIME", "TAP 7 TIME", "TAP 8 TIME"});
        const int k = pitchBlock ? i : i + 1;   // no input mix elsewhere
        const List names{"DLY IN MIX", "DLY TIME L", "DLY FEEDBK L", "DLY TIME R", "DLY FEEDBK R"};
        return k < (s.delay == 1 ? 5 : 3) ? names.begin()[k] : nullptr;
    }
    case 2:
        if (pitchBlock) return s.pitch == 4 ? of({"DETUNE"}) : s.pitch == 5 ? of({"LFO SPEED", "LFO DEPTH"}) : of({"LFO SPEED", "LFO DEPTH", "PITCH FEEDBK"});
        if (c == cfgLezlie) return of({"LEZ SEPARATION", "LEZ MOTOR", "LEZ SPEED"});
        if (c == cfgThreeBand) return of({"LFO SPEED", "LFO DEPTH"});
        if (c == cfgRing) return of({"SPECTRUM", "RING OUT MIX", "RING FX MIX"});
        return c == cfgResonator ? of({"RESO DECAY"}) : nullptr;
    case 3:
        if (c == cfgQuad || c == cfgThreeBand) return of({"LOW FREQ", "LOW GAIN", "MID FREQ", "MID WIDTH", "MID GAIN", "HIGH FREQ", "HIGH GAIN"});
        if (c == cfgFiveBand)
            return of({"LOW FREQ", "LOW GAIN", "LO-MID FREQ", "LO-MID WIDTH", "LO-MID GAIN", "MID FREQ", "MID WIDTH", "MID GAIN", "HI-MID FREQ",
                       "HI-MID WIDTH", "HI-MID GAIN", "HIGH FREQ", "HIGH GAIN"});
        if (c == cfgLezlie) return of({"HIGH ROTOR"});
        return c == cfgGraphic ? of({"16 HZ", "32 HZ", "62 HZ", "126 HZ", "250 HZ", "500 HZ", "1 KHZ", "2 KHZ", "4 KHZ", "8 KHZ", "16 KHZ"}) : nullptr;
    case 4: {
        const bool preEq = (pitchBlock || c == cfgThreeBand) && s.direct == 0;
        switch (c) {
        case cfgQuad: return preEq ? of({"DIRECT OUT", "EFFECTS OUT", "PITCH OUT", "DELAY OUT", "REVERB OUT"}) : of({"EFFECTS OUT", "EQ OUT", "PITCH OUT", "DELAY OUT", "REVERB OUT"});
        case cfgLezlie: return of({"EFFECTS OUT", "LEZLIE OUT", "DELAY OUT", "REVERB OUT"});
        case cfgGraphic: return of({"EFFECTS OUT", "EQ OUT", "DELAY OUT"});
        case cfgFiveBand: return preEq ? of({"DIRECT OUT", "EFFECTS OUT", "PITCH OUT", "DELAY OUT"}) : of({"EFFECTS OUT", "EQ OUT", "PITCH OUT", "DELAY OUT"});
        case cfgThreeBand: return preEq ? of({"DIRECT OUT", "EFFECTS OUT", "REVERB OUT"}) : of({"EFFECTS OUT", "EQ OUT", "REVERB OUT"});
        case cfgRing: return of({"DIRECT OUT", "EFFECTS OUT", "RING OUT", "DELAY OUT", "REVERB OUT"});
        case cfgResonator: return of({"DIRECT OUT", "EFFECTS OUT", "RESO OUT", "DELAY OUT", "REVERB OUT"});
        default: return nullptr;
        }
    }
    default: return nullptr;
    }
}
/// @brief The target the firmware takes @p raw for: itself, or the next there is, or the last.
inline int targetOf(const Shape& s, int raw)
{
    for (int r = std::max(raw, 0); r <= 68; ++r)
        if (targetName(s, r)) return r;
    for (int r = 68; r > 0; --r)
        if (targetName(s, r)) return r;
    return 0;
}

/// @brief @p raw as the firmware would have it for @p c: programs keep a few values that mean nothing in
///        their configuration.
inline int normal(const Control& c, int raw, int config)
{
    int low = 0, top = c.max;
    if (c.show == Show::reverbIn1) {
        if (config == cfgThreeBand) top = 1;
        else if (config != cfgQuad) low = 1;
    }
    if (c.show == Show::delayType && config != cfgFiveBand) top = 2;
    return std::clamp(raw, low, top);
}

inline void write(const Control& c, int v, const Shape& s, char* out, std::size_t size)
{
    const auto pick = [&](std::initializer_list<const char*> names) {
        std::snprintf(out, size, "%s", names.begin()[std::clamp(v, 0, static_cast<int>(names.size()) - 1)]);
    };
    const bool lezlie = s.config == cfgLezlie, direct = s.config == cfgRing || s.config == cfgResonator;
    switch (c.show) {
    case Show::number: std::snprintf(out, size, "%d", v); break;
    case Show::one: std::snprintf(out, size, "%d", v + 1); break;
    case Show::percent: std::snprintf(out, size, "%d%%", v); break;
    case Show::about: std::snprintf(out, size, "%+d", v - 99); break;
    case Show::hertz:
        if (v >= 10000) std::snprintf(out, size, "%.1f kHz", v / 1000.0);
        else std::snprintf(out, size, "%d Hz", v);
        break;
    case Show::gain: std::snprintf(out, size, "%+.2f dB", v * 0.05 - 14.0); break;
    case Show::octaves: std::snprintf(out, size, "%.2f oct", v / 100.0); break;
    case Show::millis: std::snprintf(out, size, "%d ms", v); break;
    case Show::below: std::snprintf(out, size, "%d", v - 60); break;
    case Show::semis: std::snprintf(out, size, "%+d st", v - 24); break;
    case Show::seconds: std::snprintf(out, size, "%.2f s", v / 100.0); break;
    case Show::rotor: std::snprintf(out, size, "%+d dB", v - 20); break;
    case Show::graphic: std::snprintf(out, size, "%+d dB", v - 14); break;
    case Show::balance:   // 99 either way of the middle
        if (v == 99) std::snprintf(out, size, "MIDDLE");
        else std::snprintf(out, size, "%s %d", v < 99 ? "<" : ">", std::abs(v - 99));
        break;
    case Show::onOff: pick({"OFF", "ON"}); break;
    case Show::reverbType: pick({"PLATE", "ROOM", "CHAMBER", "HALL", "REVERSE"}); break;
    case Show::delayType: pick({"MONO", "STEREO", "PING PONG", "MULTI TAP"}); break;
    case Show::pitchMode: pick({"MONO CHORUS", "ST CHORUS", "MONO FLANGE", "ST FLANGE", "DETUNE", "PHASER"}); break;
    case Show::wave: pick({"TRIANGLE", "SQUARE"}); break;
    case Show::prePost: pick({"PRE EQ", "POST EQ"}); break;
    case Show::reverbIn1:
        if (lezlie || direct) {
            const char* unit = lezlie ? "LEZLIE" : s.config == cfgRing ? "RING" : "RESO";
            if (v >= 3) std::snprintf(out, size, "DELAY IN");
            else std::snprintf(out, size, v == 2 ? "%s OUT" : "PRE %s", unit);
        } else pick({"PRE EQ", "POST EQ", "PITCH OUT", "DELAY IN"});
        break;
    case Show::reverbIn2:
        if (v > 0) std::snprintf(out, size, "DELAY OUT");
        else std::snprintf(out, size, "%s OUT", lezlie ? "LEZLIE" : s.config == cfgRing ? "RING" : s.config == cfgResonator ? "RESO" : "PITCH");
        break;
    case Show::direct: pick({"PRE EQ", "POST EQ", "PANNING", "TREMOLO"}); break;
    case Show::speed: pick({"SLOW", "FAST"}); break;
    case Show::resoGate: pick({"CONTINUOUS", "MIDI GATED"}); break;
    case Show::sampleMode: pick({"LOOPING", "ONE SHOT", "AUDIO TRIG"}); break;
    case Show::sampleMidi: pick({"OFF", "GATED", "ONE SHOT"}); break;
    case Show::source:
        if (v < 4) pick({"PITCH BEND", "AFTERTOUCH", "NOTE NUMBER", "VELOCITY"});
        else if (v == 5) std::snprintf(out, size, "MOD WHEEL");
        else std::snprintf(out, size, "CC %d", v - 4);
        break;
    case Show::target: {
        const char* name = targetName(s, targetOf(s, v));
        std::snprintf(out, size, "%s", name ? name : "-");
        break;
    }
    }
}

}  // namespace quad
