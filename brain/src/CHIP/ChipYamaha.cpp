// The Yamaha FM chips, through Aaron Giles' ymfm (BSD-3): OPL3, OPLL, OPM, OPN2, OPZ, OPQ.
#include "ChipCommon.hpp"

#include "ymfm_opl.h"
#include "ymfm_opm.h"
#include "ymfm_opn.h"
#include "ymfm_opq.h"
#include "ymfm_opz.h"

#include <array>
#include <cstring>
#include <deque>
#include <string>
#include <string_view>

/// @file ChipYamaha.cpp
/// @brief Yamaha's FM chips: OPL3, OPLL, OPM, OPN2, OPZ, OPQ.

namespace chip {
namespace {

// --- the knobs ----------------------------------------------------------------------------

const char* keep(std::string s)
{
    static std::deque<std::string> pool;   // keys made up at start-up, kept for good
    pool.push_back(std::move(s));
    return pool.back().c_str();
}

const char* const onOff[] = {"OFF", "ON"};
const char* const algNames[] = {"1", "2", "3", "4", "5", "6", "7", "8"};
const char* const dtNames[] = {"0", "+1", "+2", "+3", "-0", "-1", "-2", "-3"};
const char* const opmLfoWaves[] = {"SAW", "SQUARE", "TRI", "NOISE"};
const char* const opzWaves[] = {"W1 SINE", "W2", "W3", "W4", "W5", "W6", "W7", "W8"};
const char* const opqWaves[] = {"SINE", "W2"};
const char* const ssgNames[] = {"OFF", "\\\\\\\\", "\\___", "\\/\\/", "\\---", "////", "/---", "/\\/\\", "/___"};
const char* const opnLfo[] = {"OFF", "3.98", "5.56", "6.02", "6.37", "6.88", "9.63", "48.1", "72.2"};
const char* const opqLfo[] = {"OFF", "4 HZ", "5", "6", "7", "8", "9", "10", "47 HZ"};
const char* const oplWaves[] = {"SINE", "HALF", "ABS", "PULSE", "SINE 2X", "ABS 2X", "SQUARE", "D.SAW"};
const char* const oplCon[] = {"FM", "AM"};
const char* const opllHalf[] = {"SINE", "HALF"};
const char* const opllInst[] = {"CUSTOM", "VIOLIN", "GUITAR", "PIANO", "FLUTE", "CLARINET", "OBOE", "TRUMPET",
                                "ORGAN", "HORN", "SYNTH", "HARPSICH", "VIBRAPHN", "SYN BASS", "AC BASS", "E.GUITAR"};
const char* const opGroups[4] = {"OP 1", "OP 2", "OP 3", "OP 4"};

struct Field {
    const char* key;
    const char* label;
    int min, max;
    const char* const* names = nullptr;
};

/// @brief The four operators' knobs after @p specs, with @p defs[op][field] as defaults.
std::vector<ParamSpec> withOperators(std::vector<ParamSpec> specs, const std::vector<Field>& fields, const int (*defs)[13])
{
    for (int op = 0; op < 4; ++op)
        for (std::size_t f = 0; f < fields.size(); ++f)
            specs.push_back({keep("op" + std::to_string(op + 1) + "." + fields[f].key), fields[f].label, opGroups[op], fields[f].min, fields[f].max,
                             std::clamp(defs[op][f], fields[f].min, fields[f].max), fields[f].names});
    return specs;
}

// the defaults: an electric piano, two stacks (algorithm 5: 1 -> 2, 3 -> 4)
//                                AR D1R D2R RR D1L  TL KS MUL DT DT2 AM WAVE SSG
constexpr int fourOpDefaults[4][13] = {{31, 6, 2, 7, 5, 38, 0, 1, 0, 0, 0, 0, 0},
                                       {31, 9, 3, 7, 4, 0, 1, 1, 0, 0, 0, 0, 0},
                                       {31, 12, 4, 8, 8, 48, 0, 7, 0, 0, 0, 0, 0},
                                       {31, 7, 2, 7, 3, 4, 1, 1, 0, 0, 0, 0, 0}};

const std::vector<ParamSpec>& opmSpecs()
{
    static const std::vector<ParamSpec> s = withOperators(
        {{"alg", "ALGORITHM", "VOICE", 0, 7, 4, algNames}, {"fb", "FEEDBACK", "VOICE", 0, 7, 3},
         {"lfo", "LFO RATE", "LFO", 0, 255, 196}, {"lwave", "LFO WAVE", "LFO", 0, 3, 2, opmLfoWaves},
         {"pmd", "PM DEPTH", "LFO", 0, 127, 0}, {"amd", "AM DEPTH", "LFO", 0, 127, 0},
         {"pms", "PM SENS", "LFO", 0, 7, 0}, {"ams", "AM SENS", "LFO", 0, 3, 0}},
        {{"ar", "AR", 0, 31}, {"d1r", "D1R", 0, 31}, {"d2r", "D2R", 0, 31}, {"rr", "RR", 0, 15}, {"d1l", "D1L", 0, 15},
         {"tl", "LEVEL", 0, 127}, {"ks", "KEY SCL", 0, 3}, {"mul", "MULT", 0, 15}, {"dt", "DETUNE", 0, 7, dtNames},
         {"dt2", "DT2", 0, 3}, {"am", "AM", 0, 1, onOff}},
        fourOpDefaults);
    return s;
}

const std::vector<ParamSpec>& opzSpecs()
{
    static const std::vector<ParamSpec> s = withOperators(
        {{"alg", "ALGORITHM", "VOICE", 0, 7, 4, algNames}, {"fb", "FEEDBACK", "VOICE", 0, 7, 3},
         {"lfo", "LFO RATE", "LFO", 0, 255, 196}, {"lwave", "LFO WAVE", "LFO", 0, 3, 2, opmLfoWaves},
         {"pmd", "PM DEPTH", "LFO", 0, 127, 0}, {"amd", "AM DEPTH", "LFO", 0, 127, 0},
         {"pms", "PM SENS", "LFO", 0, 7, 0}, {"ams", "AM SENS", "LFO", 0, 3, 0}},
        {{"ar", "AR", 0, 31}, {"d1r", "D1R", 0, 31}, {"d2r", "D2R", 0, 31}, {"rr", "RR", 0, 15}, {"d1l", "D1L", 0, 15},
         {"tl", "LEVEL", 0, 127}, {"ks", "KEY SCL", 0, 3}, {"mul", "MULT", 0, 15}, {"dt", "DETUNE", 0, 7, dtNames},
         {"dt2", "DT2", 0, 3}, {"am", "AM", 0, 1, onOff}, {"wave", "WAVE", 0, 7, opzWaves}},
        fourOpDefaults);
    return s;
}

const std::vector<ParamSpec>& opn2Specs()
{
    static const std::vector<ParamSpec> s = withOperators(
        {{"alg", "ALGORITHM", "VOICE", 0, 7, 4, algNames}, {"fb", "FEEDBACK", "VOICE", 0, 7, 3},
         {"lfo", "LFO RATE", "LFO", 0, 8, 0, opnLfo}, {"pms", "PM SENS", "LFO", 0, 7, 0}, {"ams", "AM SENS", "LFO", 0, 3, 0}},
        {{"ar", "AR", 0, 31}, {"d1r", "DR", 0, 31}, {"d2r", "SR", 0, 31}, {"rr", "RR", 0, 15}, {"d1l", "SL", 0, 15},
         {"tl", "LEVEL", 0, 127}, {"ks", "KEY SCL", 0, 3}, {"mul", "MULT", 0, 15}, {"dt", "DETUNE", 0, 7, dtNames},
         {"am", "AM", 0, 1, onOff}, {"ssg", "SSG-EG", 0, 8, ssgNames}},
        // the same piano: DT2 is not there, so the columns after DETUNE move left
        [] {
            static int d[4][13];
            for (int op = 0; op < 4; ++op) {
                for (int f = 0; f < 9; ++f) d[op][f] = fourOpDefaults[op][f];
                d[op][9] = 0;   // am
                d[op][10] = 0;  // ssg
            }
            return static_cast<const int (*)[13]>(d);
        }());
    return s;
}

const std::vector<ParamSpec>& opqSpecs()
{
    static const std::vector<ParamSpec> s = withOperators(
        {{"alg", "ALGORITHM", "VOICE", 0, 7, 4, algNames}, {"fb", "FEEDBACK", "VOICE", 0, 7, 3},
         {"lfo", "LFO RATE", "LFO", 0, 8, 0, opqLfo}, {"pms", "PM SENS", "LFO", 0, 7, 0}, {"ams", "AM SENS", "LFO", 0, 3, 0},
         {"rev", "REVERB", "VOICE", 0, 1, 0, onOff}},
        {{"ar", "AR", 0, 31}, {"d1r", "DR", 0, 31}, {"d2r", "SR", 0, 31}, {"rr", "RR", 0, 15}, {"d1l", "SL", 0, 15},
         {"tl", "LEVEL", 0, 127}, {"ks", "KEY SCL", 0, 3}, {"mul", "MULT", 0, 15}, {"dt", "DETUNE", 0, 63},
         {"am", "AM", 0, 1, onOff}, {"wave", "WAVE", 0, 1, opqWaves}},
        [] {
            static int d[4][13];
            for (int op = 0; op < 4; ++op) {
                for (int f = 0; f < 8; ++f) d[op][f] = fourOpDefaults[op][f];
                d[op][8] = 0;   // detune
                d[op][9] = 0;   // am
                d[op][10] = 0;  // wave
            }
            return static_cast<const int (*)[13]>(d);
        }());
    return s;
}

const std::vector<ParamSpec>& opl3Specs()
{
    static const std::vector<ParamSpec> s = [] {
        std::vector<ParamSpec> v = {{"fb", "FEEDBACK", "VOICE", 0, 7, 4}, {"con", "CONNECT", "VOICE", 0, 1, 0, oplCon},
                                    {"dtrem", "DEEP TREM", "VOICE", 0, 1, 0, onOff}, {"dvib", "DEEP VIB", "VOICE", 0, 1, 0, onOff}};
        const Field fields[] = {{"ar", "AR", 0, 15}, {"dr", "DR", 0, 15}, {"sl", "SL", 0, 15}, {"rr", "RR", 0, 15},
                                {"tl", "LEVEL", 0, 63}, {"mul", "MULT", 0, 15}, {"ksl", "KSL", 0, 3}, {"ksr", "KSR", 0, 1, onOff},
                                {"sus", "SUSTAIN", 0, 1, onOff}, {"vib", "VIB", 0, 1, onOff}, {"trem", "TREM", 0, 1, onOff},
                                {"wave", "WAVE", 0, 7, oplWaves}};
        const int defs[2][12] = {{15, 4, 6, 6, 28, 1, 0, 0, 1, 0, 0, 0}, {15, 3, 4, 6, 0, 1, 0, 0, 1, 0, 0, 0}};
        const char* groups[2] = {"MODULATOR", "CARRIER"};
        const char* prefix[2] = {"mod.", "car."};
        for (int op = 0; op < 2; ++op)
            for (int f = 0; f < 12; ++f)
                v.push_back({keep(std::string(prefix[op]) + fields[f].key), fields[f].label, groups[op], fields[f].min, fields[f].max,
                             defs[op][f], fields[f].names});
        return v;
    }();
    return s;
}

const std::vector<ParamSpec>& opllSpecs()
{
    static const std::vector<ParamSpec> s = [] {
        std::vector<ParamSpec> v = {{"inst", "INSTRUMENT", "VOICE", 0, 15, 3, opllInst}, {"vol", "VOLUME", "VOICE", 0, 15, 13},
                                    {"sus", "SUSTAIN", "VOICE", 0, 1, 0, onOff}, {"fb", "FEEDBACK", "CUSTOM", 0, 7, 3}};
        const Field fields[] = {{"am", "AM", 0, 1, onOff}, {"vib", "VIB", 0, 1, onOff}, {"eg", "SUSTAINED", 0, 1, onOff},
                                {"ksr", "KSR", 0, 1, onOff}, {"mul", "MULT", 0, 15}, {"ksl", "KSL", 0, 3},
                                {"wave", "WAVE", 0, 1, opllHalf}, {"ar", "AR", 0, 15}, {"dr", "DR", 0, 15},
                                {"sl", "SL", 0, 15}, {"rr", "RR", 0, 15}, {"tl", "LEVEL", 0, 63}};
        const int defs[2][12] = {{0, 0, 1, 0, 1, 0, 0, 15, 4, 6, 6, 24}, {0, 0, 1, 0, 1, 0, 0, 15, 3, 4, 6, 0}};
        const char* groups[2] = {"CUSTOM MOD", "CUSTOM CAR"};
        const char* prefix[2] = {"mod.", "car."};
        for (int op = 0; op < 2; ++op)
            for (int f = 0; f < (op == 0 ? 12 : 11); ++f)   // the carrier's level is the channel's volume
                v.push_back({keep(std::string(prefix[op]) + fields[f].key), fields[f].label, groups[op], fields[f].min, fields[f].max,
                             defs[op][f], fields[f].names});
        return v;
    }();
    return s;
}

/// @brief Where the knob called @p key is, or -1.
int indexOf(const std::vector<ParamSpec>& specs, std::string_view key)
{
    for (std::size_t i = 0; i < specs.size(); ++i)
        if (key == specs[i].key) return static_cast<int>(i);
    return -1;
}

/// @brief The smallest block (octave) at which @p hz fits in an FNUM of @p bits, for a chip
///        whose frequency is fnum * rate * 2^(block - @p shift).
void fnumFor(double hz, double rate, int bits, int shift, int& block, int& fnum)
{
    for (block = 0; block < 8; ++block) {
        fnum = static_cast<int>(std::lround(hz * std::pow(2.0, shift - block) / rate));
        if (fnum < (1 << bits)) return;
    }
    block = 7;
    fnum = (1 << bits) - 1;
}

/// @brief OPM / OPZ key code and fraction of @p note: octave in bits 4-6, note in 0-3 (C# = 0,
///        no codes 3, 7, 11), a 64th of a semitone in the fraction. At 3.58 MHz, A4 is 440 Hz.
void keyCode(double note, int& kc, int& kf)
{
    static constexpr int codes[12] = {0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14};
    const double k = std::clamp(note - 61.0, -48.0, 47.98);   // from C#4
    const int whole = static_cast<int>(std::floor(k));
    kf = static_cast<int>((k - whole) * 64.0) & 63;
    const int octave = std::clamp(4 + (whole >= 0 ? whole / 12 : -((11 - whole) / 12)), 0, 7);
    const int idx = ((whole % 12) + 12) % 12;
    kc = (octave << 4) | codes[idx];
}

// --- the drivers ---------------------------------------------------------------------------

template <class C>
struct Host : ymfm::ymfm_interface {
    C chip;
    Host() : chip(*this) { chip.reset(); }
};

/// @brief What every FM driver does: the knobs kept, written to every channel when they move;
///        notes started on a channel (a playing one keyed off for a sample first, so the
///        envelope starts again); the chip's own rate resampled to the output's.
class FmChip : public Chip {
public:
    FmChip(const std::vector<ParamSpec>& specs, int channels, double chipRate, float gain)
        : specs(specs), v(defaults(specs)), ch(static_cast<std::size_t>(channels)), chipRate(chipRate), gain(gain)
    {
    }
    int voices() const override { return static_cast<int>(ch.size()); }
    void setRate(double rate) override { rs.configure(chipRate, rate); }
    void setParam(int index, int value) override
    {
        if (index < 0 || index >= static_cast<int>(v.size())) return;
        v[static_cast<std::size_t>(index)] = value;
        dirty = true;
    }
    void noteOn(int voice, int note, int velocity) override
    {
        if (voice < 0 || voice >= voices()) return;
        Channel& c = ch[static_cast<std::size_t>(voice)];
        c.note = note;
        c.velocity = velocity;
        writeChannel(voice);
        writePitch(voice);
        if (c.on) {   // keyed off for a sample, so the envelope attacks again
            writeKey(voice, false);
            c.pending = 2;
            ++pendingCount;
        } else {
            writeKey(voice, true);
        }
        c.on = true;
    }
    void noteOff(int voice) override
    {
        if (voice < 0 || voice >= voices()) return;
        Channel& c = ch[static_cast<std::size_t>(voice)];
        c.on = false;
        if (c.pending) { c.pending = 0; --pendingCount; }
        writeKey(voice, false);
    }
    void render(float* left, float* right, unsigned int frames) override
    {
        if (dirty) {
            dirty = false;
            writeGlobal();
            for (int c = 0; c < voices(); ++c) writeChannel(c);
        }
        rs.run(left, right, frames, [this](float& l, float& r) {
            if (pendingCount > 0)
                for (int c = 0; c < voices(); ++c) {
                    Channel& k = ch[static_cast<std::size_t>(c)];
                    if (k.pending && --k.pending == 0) {
                        --pendingCount;
                        writeKey(c, true);
                    }
                }
            pull(l, r);
            l *= gain;
            r *= gain;
        });
        // a DC blocker (about 7 Hz): the YM2612's DAC sits off zero, as the real one did
        for (unsigned int i = 0; i < frames; ++i) {
            const float l = left[i], r = right[i];
            dcL = l - lastL + 0.999f * dcL;
            dcR = r - lastR + 0.999f * dcR;
            lastL = l;
            lastR = r;
            left[i] = dcL;
            right[i] = dcR;
        }
    }

protected:
    struct Channel {
        int note = 60, velocity = 100;
        bool on = false;
        int pending = 0;
    };
    int p(int index) const { return index >= 0 ? v[static_cast<std::size_t>(index)] : 0; }
    int key(std::string_view k) const { return indexOf(specs, k); }
    virtual void writeGlobal() {}
    virtual void writeChannel(int c) = 0;
    virtual void writeKey(int c, bool on) = 0;
    virtual void writePitch(int c) = 0;
    virtual void pull(float& l, float& r) = 0;

    const std::vector<ParamSpec>& specs;
    std::vector<int> v;
    std::vector<Channel> ch;
    double chipRate;
    float gain;
    Resampler rs;
    bool dirty = true;
    int pendingCount = 0;
    float dcL = 0, dcR = 0, lastL = 0, lastR = 0;
};

/// @brief The four-operator chips' knobs, found by key, so one table of fields serves them all.
class FourOp : public FmChip {
public:
    enum F { ar, d1r, d2r, rr, d1l, tl, ks, mul, dt, dt2, am, wave, ssg, fieldCount };
    FourOp(const std::vector<ParamSpec>& specs, int channels, double chipRate, float gain) : FmChip(specs, channels, chipRate, gain)
    {
        static constexpr const char* names[fieldCount] = {"ar", "d1r", "d2r", "rr", "d1l", "tl", "ks", "mul", "dt", "dt2", "am", "wave", "ssg"};
        for (int o = 0; o < 4; ++o)
            for (int f = 0; f < fieldCount; ++f) map[o][f] = key("op" + std::to_string(o + 1) + "." + names[f]);
        gAlg = key("alg"), gFb = key("fb"), gLfo = key("lfo"), gLwave = key("lwave"), gPmd = key("pmd"), gAmd = key("amd");
        gPms = key("pms"), gAms = key("ams"), gRev = key("rev");
    }

protected:
    int op(int o, F f) const { return p(map[o][f]); }
    /// @brief An operator's level, a carrier's lowered by the note's velocity.
    int level(int c, int o) const
    {
        const int att = isCarrier4(p(gAlg), o) ? velocityAttenuation(ch[static_cast<std::size_t>(c)].velocity, 40) : 0;
        return std::clamp(op(o, tl) + att, 0, 127);
    }
    std::array<std::array<int, fieldCount>, 4> map{};
    int gAlg, gFb, gLfo, gLwave, gPmd, gAmd, gPms, gAms, gRev;
};

// YM2151: operators OP1..OP4 are M1, C1, M2, C2, at register offsets 0, 16, 8, 24
class Opm : public FourOp {
public:
    Opm() : FourOp(opmSpecs(), 8, 3579545.0 / 64.0, 1.0f / 16384.0f) {}

protected:
    static constexpr int slot[4] = {0, 16, 8, 24};
    void reg(int a, int d) { host.chip.write(0, static_cast<uint8_t>(a)), host.chip.write(1, static_cast<uint8_t>(d)); }
    void writeGlobal() override
    {
        reg(0x18, p(gLfo));
        reg(0x19, p(gAmd) & 0x7f);
        reg(0x19, 0x80 | (p(gPmd) & 0x7f));
        reg(0x1b, p(gLwave) & 3);
    }
    void writeChannel(int c) override
    {
        reg(0x20 + c, 0xc0 | (p(gFb) << 3) | p(gAlg));
        reg(0x38 + c, (p(gPms) << 4) | p(gAms));
        for (int o = 0; o < 4; ++o) {
            const int off = slot[o] + c;
            reg(0x40 + off, (op(o, dt) << 4) | op(o, mul));
            reg(0x60 + off, level(c, o));
            reg(0x80 + off, (op(o, ks) << 6) | op(o, ar));
            reg(0xa0 + off, (op(o, am) << 7) | op(o, d1r));
            reg(0xc0 + off, (op(o, dt2) << 6) | op(o, d2r));
            reg(0xe0 + off, (op(o, d1l) << 4) | op(o, rr));
        }
    }
    void writeKey(int c, bool on) override { reg(0x08, (on ? 0x78 : 0) | c); }
    void writePitch(int c) override
    {
        int kc = 0, kf = 0;
        keyCode(ch[static_cast<std::size_t>(c)].note, kc, kf);
        reg(0x28 + c, kc);
        reg(0x30 + c, kf << 2);
    }
    void pull(float& l, float& r) override
    {
        ymfm::ym2151::output_data out;
        host.chip.generate(&out);
        l = static_cast<float>(out.data[0]);
        r = static_cast<float>(out.data[1]);
    }
    Host<ymfm::ym2151> host;
};

// YM2414: the OPM's layout, a waveform for each operator, and its own key-on: the channel is
// named in register 8 (which also restores its release from the preset memory), then keyed in
// bit 6 of its register 0x20.
class Opz : public FourOp {
public:
    Opz() : FourOp(opzSpecs(), 8, 3579545.0 / 64.0, 1.0f / 16384.0f) {}

protected:
    static constexpr int slot[4] = {0, 16, 8, 24};
    void reg(int a, int d) { host.chip.write(0, static_cast<uint8_t>(a)), host.chip.write(1, static_cast<uint8_t>(d)); }
    void writeGlobal() override
    {
        reg(0x18, p(gLfo));
        reg(0x19, p(gAmd) & 0x7f);
        reg(0x19, 0x80 | (p(gPmd) & 0x7f));
        reg(0x1b, p(gLwave) & 3);
    }
    void writeChannel(int c) override
    {
        for (int o = 0; o < 4; ++o) {
            const int off = slot[o] + c;
            reg(0x40 + off, 0x80 | (op(o, wave) << 4));         // the waveform; marks the next E0 write as the preset
            reg(0xe0 + off, (op(o, d1l) << 4) | op(o, rr));     // ... so this one is kept for the key-on to restore
            reg(0x40 + off, (op(o, dt) << 4) | op(o, mul));
            reg(0x60 + off, level(c, o));
            reg(0x80 + off, (op(o, ks) << 6) | op(o, ar));
            reg(0xa0 + off, (op(o, am) << 7) | op(o, d1r));
            reg(0xc0 + off, (op(o, dt2) << 6) | (op(o, d2r) & 0x1f));
        }
        reg(0x38 + c, (p(gPms) << 4) | p(gAms));
        control(c);
    }
    void control(int c)
    {
        reg(0x08, c);
        reg(0x20 + c, 0x80 | (ch[static_cast<std::size_t>(c)].on && !ch[static_cast<std::size_t>(c)].pending ? 0x40 : 0) |
                          (p(gFb) << 3) | p(gAlg));
    }
    void writeKey(int c, bool on) override
    {
        reg(0x08, c);
        reg(0x20 + c, 0x80 | (on ? 0x40 : 0) | (p(gFb) << 3) | p(gAlg));
    }
    void writePitch(int c) override
    {
        int kc = 0, kf = 0;
        keyCode(ch[static_cast<std::size_t>(c)].note, kc, kf);
        reg(0x28 + c, kc);
        reg(0x30 + c, (kf << 2) | 1);   // bit 0: both outputs
    }
    void pull(float& l, float& r) override
    {
        ymfm::ym2414::output_data out;
        host.chip.generate(&out);
        l = static_cast<float>(out.data[0]);
        r = static_cast<float>(out.data[1]);
    }
    Host<ymfm::ym2414> host;
};

// YM2612: six channels in two halves of three; operators OP1..OP4 at offsets 0, 8, 4, 12
class Opn2 : public FourOp {
public:
    Opn2() : FourOp(opn2Specs(), 6, 7670453.0 / 144.0, 1.0f / 8192.0f) {}

protected:
    static constexpr int slot[4] = {0, 8, 4, 12};
    void reg(int part, int a, int d)
    {
        host.chip.write(static_cast<uint32_t>(part * 2), static_cast<uint8_t>(a));
        host.chip.write(static_cast<uint32_t>(part * 2 + 1), static_cast<uint8_t>(d));
    }
    void writeGlobal() override
    {
        reg(0, 0x22, p(gLfo) > 0 ? 0x08 | (p(gLfo) - 1) : 0);
        reg(0, 0x27, 0);
        reg(0, 0x2b, 0);
    }
    void writeChannel(int c) override
    {
        const int part = c / 3, k = c % 3;
        reg(part, 0xb0 + k, (p(gFb) << 3) | p(gAlg));
        reg(part, 0xb4 + k, 0xc0 | (p(gAms) << 4) | p(gPms));
        for (int o = 0; o < 4; ++o) {
            const int off = slot[o] + k;
            reg(part, 0x30 + off, (op(o, dt) << 4) | op(o, mul));
            reg(part, 0x40 + off, level(c, o));
            reg(part, 0x50 + off, (op(o, ks) << 6) | op(o, ar));
            reg(part, 0x60 + off, (op(o, am) << 7) | op(o, d1r));
            reg(part, 0x70 + off, op(o, d2r));
            reg(part, 0x80 + off, (op(o, d1l) << 4) | op(o, rr));
            reg(part, 0x90 + off, op(o, ssg) ? 0x08 | (op(o, ssg) - 1) : 0);
        }
    }
    void writeKey(int c, bool on) override { reg(0, 0x28, (on ? 0xf0 : 0) | (c < 3 ? c : c + 1)); }
    void writePitch(int c) override
    {
        int block = 0, fnum = 0;
        fnumFor(noteHz(ch[static_cast<std::size_t>(c)].note), chipRate, 11, 21, block, fnum);
        const int part = c / 3, k = c % 3;
        reg(part, 0xa4 + k, (block << 3) | (fnum >> 8));
        reg(part, 0xa0 + k, fnum & 0xff);
    }
    void pull(float& l, float& r) override
    {
        ymfm::ym2612::output_data out;
        host.chip.generate(&out);
        l = static_cast<float>(out.data[0]);
        r = static_cast<float>(out.data[1]);
    }
    Host<ymfm::ym2612> host;
};

// YM3806: registers written directly; operators in order at 0, 8, 16, 24; two frequencies a
// channel (operators 1 & 3, 2 & 4), both set alike
class Opq : public FourOp {
public:
    Opq() : FourOp(opqSpecs(), 8, 3579545.0 / 64.0, 1.0f / 16384.0f) {}

protected:
    void reg(int a, int d) { host.chip.write(static_cast<uint32_t>(a), static_cast<uint8_t>(d)); }
    void writeGlobal() override { reg(0x04, p(gLfo) > 0 ? (p(gLfo) - 1) : 0x08); }
    void writeChannel(int c) override
    {
        reg(0x10 + c, 0xc0 | (p(gFb) << 3) | p(gAlg));
        reg(0x18 + c, (p(gRev) << 7) | (p(gPms) << 4) | p(gAms));
        for (int o = 0; o < 4; ++o) {
            const int off = o * 8 + c;
            reg(0x40 + off, op(o, dt) & 0x3f);
            reg(0x40 + off, 0x80 | op(o, mul));
            reg(0x60 + off, level(c, o));
            reg(0x80 + off, (op(o, ks) << 6) | op(o, ar));
            reg(0xa0 + off, (op(o, am) << 7) | (op(o, wave) << 6) | op(o, d1r));
            reg(0xc0 + off, op(o, d2r));
            reg(0xe0 + off, (op(o, d1l) << 4) | op(o, rr));
        }
    }
    void writeKey(int c, bool on) override { reg(0x05, (on ? 0x78 : 0) | c); }
    void writePitch(int c) override
    {
        int block = 0, fnum = 0;
        fnumFor(noteHz(ch[static_cast<std::size_t>(c)].note), chipRate, 12, 22, block, fnum);
        reg(0x20 + c, (block << 4) | (fnum >> 8));
        reg(0x28 + c, (block << 4) | (fnum >> 8));
        reg(0x30 + c, fnum & 0xff);
        reg(0x38 + c, fnum & 0xff);
    }
    void pull(float& l, float& r) override
    {
        ymfm::ym3806::output_data out;
        host.chip.generate(&out);
        l = static_cast<float>(out.data[0]);
        r = static_cast<float>(out.data[1]);
    }
    Host<ymfm::ym3806> host;
};

// YMF262: eighteen 2-operator channels, in two banks of nine; OPL3 mode on
class Opl3 : public FmChip {
public:
    Opl3() : FmChip(opl3Specs(), 18, 14318180.0 / 288.0, 1.0f / 16384.0f)
    {
        reg(0x105, 0x01);   // OPL3 mode
        reg(0x104, 0x00);   // every channel 2-operator
    }

protected:
    enum { fb, con, dtrem, dvib, opBase };
    enum F { ar, dr, sl, rr, tl, mul, ksl, ksr, sus, vib, trem, wave, fieldCount };
    int op(int o, F f) const { return p(opBase + o * fieldCount + f); }
    void reg(int a, int d)
    {
        host.chip.write(a >= 0x100 ? 2u : 0u, static_cast<uint8_t>(a & 0xff));
        host.chip.write(a >= 0x100 ? 3u : 1u, static_cast<uint8_t>(d));
    }
    static int bank(int c) { return c >= 9 ? 0x100 : 0; }
    void writeGlobal() override { reg(0xbd, (p(dtrem) << 7) | (p(dvib) << 6)); }
    void writeChannel(int c) override
    {
        static constexpr int modSlot[9] = {0, 1, 2, 8, 9, 10, 16, 17, 18};
        const int b = bank(c), k = c % 9;
        const int att = velocityAttenuation(ch[static_cast<std::size_t>(c)].velocity, 20);
        for (int o = 0; o < 2; ++o) {
            const int s = b + modSlot[k] + o * 3;
            const bool carrier = o == 1 || p(con) == 1;
            reg(0x20 + s, (op(o, trem) << 7) | (op(o, vib) << 6) | (op(o, sus) << 5) | (op(o, ksr) << 4) | op(o, mul));
            reg(0x40 + s, (op(o, ksl) << 6) | std::clamp(op(o, tl) + (carrier ? att : 0), 0, 63));
            reg(0x60 + s, (op(o, ar) << 4) | op(o, dr));
            reg(0x80 + s, (op(o, sl) << 4) | op(o, rr));
            reg(0xe0 + s, op(o, wave));
        }
        reg(b + 0xc0 + k, 0x30 | (p(fb) << 1) | p(con));
    }
    void block(int c, bool key)
    {
        int blk = 0, fnum = 0;
        fnumFor(noteHz(ch[static_cast<std::size_t>(c)].note), chipRate, 10, 20, blk, fnum);
        const int b = bank(c), k = c % 9;
        reg(b + 0xa0 + k, fnum & 0xff);
        reg(b + 0xb0 + k, (key ? 0x20 : 0) | (blk << 2) | (fnum >> 8));
    }
    void writeKey(int c, bool on) override { block(c, on); }
    void writePitch(int c) override { block(c, ch[static_cast<std::size_t>(c)].on && !ch[static_cast<std::size_t>(c)].pending); }
    void pull(float& l, float& r) override
    {
        ymfm::ymf262::output_data out;
        host.chip.generate(&out);
        l = static_cast<float>(out.data[0]);
        r = static_cast<float>(out.data[1]);
    }
    Host<ymfm::ymf262> host;
};

// YM2413: nine channels, each one of 15 built-in instruments or the one custom patch
class Opll : public FmChip {
public:
    Opll() : FmChip(opllSpecs(), 9, 3579545.0 / 72.0, 1.0f / 4096.0f) { reg(0x0e, 0); }

protected:
    enum { inst, vol, sus, fb, modBase };
    enum F { am, vib, eg, ksr, mul, ksl, wave, ar, dr, sl, rr, tl };
    static constexpr int carBase = modBase + 12;
    int m(F f) const { return p(modBase + f); }
    int k(F f) const { return p(carBase + f); }
    void reg(int a, int d) { host.chip.write(0, static_cast<uint8_t>(a)), host.chip.write(1, static_cast<uint8_t>(d)); }
    void writeGlobal() override
    {
        reg(0x00, (m(am) << 7) | (m(vib) << 6) | (m(eg) << 5) | (m(ksr) << 4) | m(mul));
        reg(0x01, (k(am) << 7) | (k(vib) << 6) | (k(eg) << 5) | (k(ksr) << 4) | k(mul));
        reg(0x02, (m(ksl) << 6) | m(tl));
        reg(0x03, (k(ksl) << 6) | (k(wave) << 4) | (m(wave) << 3) | p(fb));
        reg(0x04, (m(ar) << 4) | m(dr));
        reg(0x05, (k(ar) << 4) | k(dr));
        reg(0x06, (m(sl) << 4) | m(rr));
        reg(0x07, (k(sl) << 4) | k(rr));
    }
    void writeChannel(int c) override
    {
        const int att = std::clamp(15 - p(vol) + velocityAttenuation(ch[static_cast<std::size_t>(c)].velocity, 10), 0, 15);
        reg(0x30 + c, (p(inst) << 4) | att);
    }
    void block(int c, bool key)
    {
        int blk = 0, fnum = 0;
        fnumFor(noteHz(ch[static_cast<std::size_t>(c)].note), chipRate, 9, 19, blk, fnum);
        reg(0x10 + c, fnum & 0xff);
        reg(0x20 + c, (p(sus) << 5) | (key ? 0x10 : 0) | (blk << 1) | (fnum >> 8));
    }
    void writeKey(int c, bool on) override { block(c, on); }
    void writePitch(int c) override { block(c, ch[static_cast<std::size_t>(c)].on && !ch[static_cast<std::size_t>(c)].pending); }
    void pull(float& l, float& r) override
    {
        ymfm::ym2413::output_data out;
        host.chip.generate(&out);
        l = r = static_cast<float>(out.data[0] + out.data[1]);
    }
    Host<ymfm::ym2413> host;
};

// --- presets ---------------------------------------------------------------------------------

using Values = std::vector<std::pair<const char*, int>>;

/// @brief A four-operator patch written once for every 4-op chip: per operator AR, D1R, D2R,
///        RR, D1L, LEVEL, MULT, DETUNE.
Values fourOp(int alg, int fb, const int (&ops)[4][8])
{
    static constexpr const char* fields[8] = {"ar", "d1r", "d2r", "rr", "d1l", "tl", "mul", "dt"};
    Values v = {{"alg", alg}, {"fb", fb}};
    for (int o = 0; o < 4; ++o)
        for (int f = 0; f < 8; ++f) v.push_back({keep("op" + std::to_string(o + 1) + "." + fields[f]), ops[o][f]});
    return v;
}

const std::vector<Preset>& fourOpPresets()
{
    static const std::vector<Preset> p = {
        {"E.PIANO", {}},
        {"BASS", fourOp(0, 5, {{31, 12, 4, 8, 6, 28, 0, 0}, {31, 14, 6, 8, 8, 34, 1, 0}, {31, 10, 4, 8, 6, 30, 1, 0}, {31, 8, 3, 9, 4, 0, 1, 0}})},
        {"BRASS", fourOp(3, 6, {{18, 6, 2, 7, 3, 30, 1, 0}, {16, 5, 2, 7, 3, 36, 1, 1}, {17, 6, 2, 7, 3, 40, 1, 5}, {15, 4, 1, 7, 2, 0, 1, 0}})},
        {"BELL", fourOp(4, 0, {{31, 5, 2, 5, 6, 34, 7, 0}, {31, 4, 1, 4, 5, 0, 2, 0}, {31, 6, 2, 5, 7, 42, 13, 3}, {31, 3, 1, 4, 4, 6, 4, 0}})},
        {"ORGAN", fourOp(7, 0, {{31, 0, 0, 10, 0, 6, 1, 0}, {31, 0, 0, 10, 0, 10, 2, 0}, {31, 0, 0, 10, 0, 14, 4, 0}, {31, 0, 0, 10, 0, 18, 8, 0}})},
        {"STRINGS", fourOp(4, 2, {{12, 3, 1, 6, 2, 38, 1, 1}, {10, 3, 1, 6, 2, 2, 1, 0}, {12, 3, 1, 6, 2, 40, 1, 5}, {10, 3, 1, 6, 2, 4, 1, 0}})},
        {"PLUCK", fourOp(4, 4, {{31, 14, 6, 8, 10, 30, 3, 0}, {31, 11, 6, 7, 9, 0, 1, 0}, {31, 16, 8, 8, 12, 36, 5, 0}, {31, 12, 6, 7, 10, 6, 1, 0}})},
    };
    return p;
}

const std::vector<Preset>& opl3Presets()
{
    static const std::vector<Preset> p = {
        {"PIANO", {}},
        {"ORGAN", {{"con", 1}, {"mod.ar", 15}, {"mod.dr", 0}, {"mod.sl", 0}, {"mod.tl", 8}, {"mod.mul", 2}, {"car.dr", 0}, {"car.sl", 0}, {"car.rr", 8}}},
        {"BASS", {{"fb", 6}, {"mod.dr", 6}, {"mod.tl", 20}, {"mod.wave", 1}, {"car.dr", 5}, {"car.sl", 8}, {"car.rr", 9}}},
        {"BRASS", {{"fb", 5}, {"mod.ar", 9}, {"mod.tl", 22}, {"car.ar", 8}, {"car.dr", 1}, {"car.sl", 2}, {"car.wave", 0}}},
        {"BELL", {{"fb", 0}, {"mod.mul", 7}, {"mod.tl", 26}, {"mod.dr", 2}, {"car.mul", 2}, {"car.dr", 2}, {"car.sl", 10}, {"car.rr", 3}, {"car.sus", 0}}},
        {"SQUARE LEAD", {{"fb", 0}, {"mod.tl", 63}, {"car.wave", 6}, {"car.dr", 0}, {"car.sl", 0}}},
    };
    return p;
}

const std::vector<Preset>& opllPresets()
{
    static const std::vector<Preset> p = [] {
        std::vector<Preset> v;
        for (int i = 1; i < 16; ++i) v.push_back({opllInst[i], {{"inst", i}}});
        v.push_back({"CUSTOM", {{"inst", 0}}});
        return v;
    }();
    return p;
}

}  // namespace

const std::vector<ParamSpec>& yamahaParams(Type type)
{
    static const std::vector<ParamSpec> none;
    switch (type) {
    case Type::opl3: return opl3Specs();
    case Type::opll: return opllSpecs();
    case Type::opm: return opmSpecs();
    case Type::opn2: return opn2Specs();
    case Type::opz: return opzSpecs();
    case Type::opq: return opqSpecs();
    default: return none;
    }
}

const std::vector<Preset>& yamahaPresets(Type type)
{
    static const std::vector<Preset> none;
    switch (type) {
    case Type::opl3: return opl3Presets();
    case Type::opll: return opllPresets();
    case Type::opm:
    case Type::opn2:
    case Type::opz:
    case Type::opq: return fourOpPresets();
    default: return none;
    }
}

std::unique_ptr<Chip> makeYamaha(Type type)
{
    switch (type) {
    case Type::opl3: return std::make_unique<Opl3>();
    case Type::opll: return std::make_unique<Opll>();
    case Type::opm: return std::make_unique<Opm>();
    case Type::opn2: return std::make_unique<Opn2>();
    case Type::opz: return std::make_unique<Opz>();
    case Type::opq: return std::make_unique<Opq>();
    default: return nullptr;
    }
}

}  // namespace chip
