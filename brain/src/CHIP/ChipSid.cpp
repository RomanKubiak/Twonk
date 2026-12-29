// The SID, 6581 and 8580, through reSIDfp (libsidplayfp's, GPL), played the way the SidStation
// is: each of the three voices a patch of its own (its waveforms, sync, ring, pulse width,
// tuning, glide and envelope), its own 8-step wavetable (waveform bits, pulse width and an
// arpeggio note a step, at a rate, looping), its own pitch and pulse-width LFOs; and the filter,
// its LFO and the master volume shared. The voices take the notes in turn (POLY), or all three
// play each note, layered (UNISON).
#include "ChipCommon.hpp"

#include "SID.h"

#include <array>
#include <deque>
#include <string>

/// @file ChipSid.cpp
/// @brief The SID, 6581 and 8580.

namespace chip {

namespace {

const char* const offOn[] = {"OFF", "ON"};
const char* const lfoNames[] = {"SINE", "TRIANGLE", "SAW", "SQUARE", "RANDOM"};
const char* const modeNames[] = {"POLY", "UNISON"};

}  // namespace

int sidVoiceBase(int voice) { return voice * sidVoiceSize; }
int sidGlobalBase() { return 3 * sidVoiceSize; }
const char* const* sidLfoNames() { return lfoNames; }

namespace {

const std::vector<ParamSpec>& specs()
{
    static const std::vector<ParamSpec> s = [] {
        std::vector<ParamSpec> v;
        static std::deque<std::string> keys;
        const auto key = [](std::string k) { keys.push_back(std::move(k)); return keys.back().c_str(); };
        for (int i = 0; i < 3; ++i) {
            static const char* groups[3] = {"VOICE 1", "VOICE 2", "VOICE 3"};
            const char* g = groups[i];
            const std::string p = "v" + std::to_string(i + 1) + ".";
            const int start = static_cast<int>(v.size());
            v.push_back({key(p + "tri"), "TRI", g, 0, 1, 0, offOn});
            v.push_back({key(p + "saw"), "SAW", g, 0, 1, 0, offOn});
            v.push_back({key(p + "pulse"), "PULSE", g, 0, 1, 1, offOn});
            v.push_back({key(p + "noise"), "NOISE", g, 0, 1, 0, offOn});
            v.push_back({key(p + "sync"), "SYNC", g, 0, 1, 0, offOn});
            v.push_back({key(p + "ring"), "RING", g, 0, 1, 0, offOn});
            v.push_back({key(p + "test"), "TEST", g, 0, 1, 0, offOn});
            v.push_back({key(p + "pw"), "PULSE WIDTH", g, 0, 4095, 2048});
            v.push_back({key(p + "coarse"), "COARSE", g, -24, 24, 0});
            v.push_back({key(p + "fine"), "FINE", g, -50, 50, 0});
            v.push_back({key(p + "glide"), "GLIDE", g, 0, 99, 0});
            v.push_back({key(p + "a"), "ATTACK", g, 0, 15, 0});
            v.push_back({key(p + "d"), "DECAY", g, 0, 15, 9});
            v.push_back({key(p + "s"), "SUSTAIN", g, 0, 15, 8});
            v.push_back({key(p + "r"), "RELEASE", g, 0, 15, 7});
            v.push_back({key(p + "wt"), "WAVETABLE", g, 0, 1, 0, offOn});
            v.push_back({key(p + "wtrate"), "RATE", g, 0, 99, 80});
            v.push_back({key(p + "wtlen"), "LENGTH", g, 1, 8, 4});
            v.push_back({key(p + "wtloop"), "LOOP", g, 1, 8, 1});
            for (int st = 0; st < 8; ++st) {
                const std::string q = p + "s" + std::to_string(st + 1) + ".";
                v.push_back({key(q + "wave"), "WAVE", g, 0, 127, 4});
                v.push_back({key(q + "pw"), "PW", g, 0, 15, 0});
                v.push_back({key(q + "arp"), "ARP", g, -24, 24, 0});
            }
            v.push_back({key(p + "pmshape"), "PITCH LFO", g, 0, 4, 0, lfoNames});
            v.push_back({key(p + "pmrate"), "RATE", g, 0, 99, 50});
            v.push_back({key(p + "pmdepth"), "DEPTH", g, 0, 99, 0});
            v.push_back({key(p + "pmdelay"), "DELAY", g, 0, 99, 20});
            v.push_back({key(p + "pwshape"), "PW LFO", g, 0, 4, 1, lfoNames});
            v.push_back({key(p + "pwrate"), "RATE", g, 0, 99, 25});
            v.push_back({key(p + "pwdepth"), "DEPTH", g, 0, 99, 40});
            v.push_back({key(p + "pwdelay"), "DELAY", g, 0, 99, 0});
            (void)start;
        }
        const char* g = "GLOBAL";
        v.push_back({"fv1", "V1", g, 0, 1, 1, offOn});
        v.push_back({"fv2", "V2", g, 0, 1, 1, offOn});
        v.push_back({"fv3", "V3", g, 0, 1, 1, offOn});
        v.push_back({"fext", "EXT", g, 0, 1, 0, offOn});
        v.push_back({"lp", "LP", g, 0, 1, 1, offOn});
        v.push_back({"bp", "BP", g, 0, 1, 0, offOn});
        v.push_back({"hp", "HP", g, 0, 1, 0, offOn});
        v.push_back({"cutoff", "CUTOFF", g, 0, 2047, 1100});
        v.push_back({"res", "RESONANCE", g, 0, 15, 6});
        v.push_back({"cmshape", "CUTOFF LFO", g, 0, 4, 1, lfoNames});
        v.push_back({"cmrate", "RATE", g, 0, 99, 30});
        v.push_back({"cmdepth", "DEPTH", g, 0, 99, 0});
        v.push_back({"cmdelay", "DELAY", g, 0, 99, 0});
        v.push_back({"v3off", "V3 OFF", g, 0, 1, 0, offOn});
        v.push_back({"vol", "VOLUME", g, 0, 15, 15});
        v.push_back({"mode", "VOICES", g, 0, 1, 0, modeNames});
        return v;
    }();
    return s;
}

// the knobs of a voice, from its base
enum V { vTri, vSaw, vPulse, vNoise, vSync, vRing, vTest, vPw, vCoarse, vFine, vGlide, vA, vD, vS, vR,
         vWt, vWtRate, vWtLen, vWtLoop, vSteps, vPmShape = vSteps + 24, vPmRate, vPmDepth, vPmDelay, vPwShape, vPwRate, vPwDepth, vPwDelay, vCount };
static_assert(vCount == sidVoiceSize, "the voice's knobs");
enum G { gV1, gV2, gV3, gExt, gLp, gBp, gHp, gCutoff, gRes, gCmShape, gCmRate, gCmDepth, gCmDelay, gV3Off, gVol, gMode };

constexpr double clock = 985248.0;   // a PAL C64

/// @brief An LFO of the SidStation's shapes, -1..1, faded in after its delay.
struct Lfo {
    double phase = 0.0, held = 0.0;
    std::uint32_t seed = 1;
    double run(double dt, int shape, int rate, int delay, double age)
    {
        const double before = phase;
        phase += dt * (0.05 + rate * rate * 0.0025);   // 0.05 .. 24 Hz
        phase -= std::floor(phase);
        double w = 0.0;
        switch (shape) {
        case 0: w = std::sin(phase * 6.283185307179586); break;
        case 1: w = 4.0 * std::fabs(phase - 0.5) - 1.0; break;
        case 2: w = 2.0 * phase - 1.0; break;
        case 3: w = phase < 0.5 ? 1.0 : -1.0; break;
        default:
            if (phase < before) seed = seed * 1103515245u + 12345u, held = ((seed >> 8) & 0xffff) / 32767.5 - 1.0;
            w = held;
            break;
        }
        const double d = delay * 0.03;   // up to 3 s, then a fade in
        return w * std::clamp((age - d) / 0.25, 0.0, 1.0);
    }
};

class Sid : public Chip {
public:
    explicit Sid(reSIDfp::ChipModel model) : v(defaults(specs()))
    {
        sid.setChipModel(model);
        sid.reset();
    }
    int voices() const override { return 3; }
    void setRate(double r) override
    {
        rate = r;
        sid.setSamplingParameters(clock, reSIDfp::DECIMATE, r);
        dirty = true;
    }
    void setParam(int index, int value) override
    {
        if (index < 0 || index >= static_cast<int>(v.size())) return;
        v[static_cast<std::size_t>(index)] = value;
        dirty = true;
    }
    void noteOn(int voice, int note, int) override
    {
        if (g(gMode) == 1) {
            for (int i = 0; i < 3; ++i) start(i, note);
        } else if (voice >= 0 && voice < 3) {
            start(voice, note);
        }
    }
    void noteOff(int voice) override
    {
        if (g(gMode) == 1) {
            for (int i = 0; i < 3; ++i) stop(i);
        } else if (voice >= 0 && voice < 3) {
            stop(voice);
        }
    }
    void render(float* left, float* right, unsigned int frames) override
    {
        if (rate <= 0.0) {
            std::fill(left, left + frames, 0.0f);
            std::fill(right, right + frames, 0.0f);
            return;
        }
        for (unsigned int done = 0; done < frames;) {   // the software side moves in steps of 64 frames
            const unsigned int n = std::min(64u, frames - done);
            control(n / rate);
            sid.clock(buffer.data(), static_cast<int>(n));
            for (unsigned int i = 0; i < n; ++i) left[done + i] = right[done + i] = buffer[i] * (1.0f / 32768.0f);
            done += n;
        }
    }

private:
    struct Voice {
        double note = 60.0, pitch = 60.0;   ///< the note played, and where the glide has it
        bool gate = false, started = false;
        double age = 0.0, wtTime = 0.0;
        int wtStep = 0;
        Lfo pm, pwm;
    };
    int k(int voice, int knob) const { return v[static_cast<std::size_t>(sidVoiceBase(voice) + knob)]; }
    int g(int knob) const { return v[static_cast<std::size_t>(sidGlobalBase() + knob)]; }
    void reg(int a, int d) { sid.write(a, static_cast<uint8_t>(d)); }
    /// @brief The waveform bits of voice @p i now: its wavetable step's, or its own switches.
    int waveBits(int i) const
    {
        if (k(i, vWt)) {   // a step's bits: tri, saw, pulse, noise, sync, ring, test
            const int w = k(i, vSteps + voice[static_cast<std::size_t>(i)].wtStep * 3);
            return ((w & 1) ? 0x10 : 0) | ((w & 2) ? 0x20 : 0) | ((w & 4) ? 0x40 : 0) | ((w & 8) ? 0x80 : 0) |
                   ((w & 16) ? 0x02 : 0) | ((w & 32) ? 0x04 : 0) | ((w & 64) ? 0x08 : 0);
        }
        return (k(i, vTri) ? 0x10 : 0) | (k(i, vSaw) ? 0x20 : 0) | (k(i, vPulse) ? 0x40 : 0) | (k(i, vNoise) ? 0x80 : 0) |
               (k(i, vSync) ? 0x02 : 0) | (k(i, vRing) ? 0x04 : 0) | (k(i, vTest) ? 0x08 : 0);
    }
    int controlBits(int i) const { return waveBits(i) | (voice[static_cast<std::size_t>(i)].gate ? 0x01 : 0); }
    void start(int i, int note)
    {
        Voice& x = voice[static_cast<std::size_t>(i)];
        if (x.gate) {   // gate off and on again, so the envelope restarts
            x.gate = false;
            reg(i * 7 + 4, controlBits(i));
        }
        x.note = note;
        if (!x.started || k(i, vGlide) == 0) x.pitch = note;
        x.started = true;
        x.gate = true;
        x.age = 0.0;
        x.wtStep = 0;
        x.wtTime = 0.0;
        reg(i * 7 + 5, (k(i, vA) << 4) | k(i, vD));
        reg(i * 7 + 6, (k(i, vS) << 4) | k(i, vR));
        reg(i * 7 + 4, controlBits(i));
    }
    bool resting() const override
    {
        for (int i = 0; i < 3; ++i)
            if (voice[static_cast<std::size_t>(i)].gate || sid.envelopeLevel(i) != 0) return false;
        return true;
    }
    void stop(int i)
    {
        voice[static_cast<std::size_t>(i)].gate = false;
        reg(i * 7 + 4, controlBits(i));
    }
    /// @brief Once a step: the patch's registers when they moved; then each voice's glide,
    ///        wavetable, LFOs, and the filter's cutoff and its LFO.
    void control(double dt)
    {
        if (dirty) {
            dirty = false;
            for (int i = 0; i < 3; ++i) {
                reg(i * 7 + 5, (k(i, vA) << 4) | k(i, vD));
                reg(i * 7 + 6, (k(i, vS) << 4) | k(i, vR));
            }
            reg(0x17, (g(gRes) << 4) | (g(gV1) ? 1 : 0) | (g(gV2) ? 2 : 0) | (g(gV3) ? 4 : 0) | (g(gExt) ? 8 : 0));
            reg(0x18, (g(gLp) ? 0x10 : 0) | (g(gBp) ? 0x20 : 0) | (g(gHp) ? 0x40 : 0) | (g(gV3Off) ? 0x80 : 0) | g(gVol));
        }
        for (int i = 0; i < 3; ++i) {
            Voice& x = voice[static_cast<std::size_t>(i)];
            x.age += dt;
            // glide towards the note
            const double glide = k(i, vGlide) * 0.015;
            x.pitch = glide <= 0.0 ? x.note : x.pitch + (x.note - x.pitch) * std::min(1.0, dt / glide * 3.0);
            // the wavetable's steps
            int arp = 0, stepPw = 0;
            if (k(i, vWt)) {
                const double period = 0.005 + (99 - k(i, vWtRate)) / 99.0 * 0.25;
                x.wtTime += dt;
                while (x.wtTime >= period) {
                    x.wtTime -= period;
                    x.wtStep = x.wtStep + 1 >= k(i, vWtLen) ? std::clamp(k(i, vWtLoop), 1, k(i, vWtLen)) - 1 : x.wtStep + 1;
                }
                arp = k(i, vSteps + x.wtStep * 3 + 2);
                stepPw = k(i, vSteps + x.wtStep * 3 + 1);
            }
            reg(i * 7 + 4, controlBits(i));
            // pitch: the note, tuning, the arpeggio step and the pitch LFO
            const double pm = x.pm.run(dt, k(i, vPmShape), k(i, vPmRate), k(i, vPmDelay), x.age);
            const double depth = k(i, vPmDepth) / 99.0;
            const double semis = x.pitch + k(i, vCoarse) + k(i, vFine) / 100.0 + arp + pm * depth * depth * 3.0;
            const int f = std::clamp(static_cast<int>(noteHz(semis) * 16777216.0 / clock), 0, 65535);
            reg(i * 7 + 0, f & 0xff);
            reg(i * 7 + 1, f >> 8);
            // pulse width: its own, a step's (when set), and the PW LFO
            const double pwm = x.pwm.run(dt, k(i, vPwShape), k(i, vPwRate), k(i, vPwDelay), x.age);
            const int base = stepPw > 0 ? stepPw * 273 : k(i, vPw);
            const int width = std::clamp(base + static_cast<int>(pwm * k(i, vPwDepth) / 99.0 * 2000.0), 8, 4087);
            reg(i * 7 + 2, width & 0xff);
            reg(i * 7 + 3, width >> 8);
        }
        cutAge += dt;
        const double cm = cutLfo.run(dt, g(gCmShape), g(gCmRate), g(gCmDelay), cutAge);
        const int fc = std::clamp(g(gCutoff) + static_cast<int>(cm * g(gCmDepth) / 99.0 * 1024.0), 0, 2047);
        reg(0x15, fc & 7);
        reg(0x16, fc >> 3);
    }

    reSIDfp::SID sid;
    std::vector<int> v;
    std::array<Voice, 3> voice{};
    std::array<int16_t, 64> buffer{};
    Lfo cutLfo;
    double rate = 0.0, cutAge = 0.0;
    bool dirty = true;
};

/// @brief A preset's overrides, the same for all three voices (each gets its own copy).
std::vector<std::pair<const char*, int>> allVoices(std::initializer_list<std::pair<const char*, int>> each,
                                                   std::initializer_list<std::pair<const char*, int>> rest = {})
{
    static std::deque<std::string> keys;
    std::vector<std::pair<const char*, int>> out(rest);
    for (int i = 0; i < 3; ++i)
        for (const auto& [k, val] : each) {
            keys.push_back("v" + std::to_string(i + 1) + "." + k);
            out.push_back({keys.back().c_str(), val});
        }
    return out;
}

}  // namespace

const std::vector<ParamSpec>& sidParams() { return specs(); }

const std::vector<Preset>& sidPresets()
{
    static const std::vector<Preset> p = {
        {"PWM LEAD", {}},
        {"ACID BASS", allVoices({{"pulse", 0}, {"saw", 1}, {"a", 0}, {"d", 6}, {"s", 0}, {"r", 4}, {"glide", 20}},
                                {{"cutoff", 300}, {"res", 13}, {"cmshape", 1}, {"cmrate", 20}, {"cmdepth", 40}})},
        {"ARP CHORD", allVoices({{"wt", 1}, {"wtrate", 88}, {"wtlen", 3}, {"wtloop", 1}, {"s2.arp", 4}, {"s3.arp", 7}, {"s1.wave", 4}, {"s2.wave", 4},
                                 {"s3.wave", 4}, {"d", 10}, {"s", 6}})},
        {"C64 DRUM", allVoices({{"wt", 1}, {"wtrate", 92}, {"wtlen", 4}, {"wtloop", 4}, {"s1.wave", 8}, {"s1.arp", 24}, {"s2.wave", 4}, {"s2.arp", 0},
                                {"s3.wave", 1}, {"s3.arp", -5}, {"s4.wave", 1}, {"s4.arp", -12}, {"a", 0}, {"d", 8}, {"s", 0}, {"r", 6}},
                               {{"lp", 0}})},
        {"UNISON SAW", {{"mode", 1}, {"v1.pulse", 0}, {"v1.saw", 1}, {"v2.pulse", 0}, {"v2.saw", 1}, {"v2.fine", 12}, {"v3.pulse", 0}, {"v3.saw", 1},
                        {"v3.fine", -12}, {"cutoff", 1500}, {"res", 3}}},
        {"SYNC SWEEP", {{"mode", 1}, {"v1.pulse", 0}, {"v1.saw", 1}, {"v1.sync", 1}, {"v1.coarse", 12}, {"v1.pmshape", 2}, {"v1.pmdepth", 70},
                        {"v1.pmrate", 15}, {"v3.pulse", 0}, {"v3.tri", 1}, {"v3.a", 15}, {"v3.s", 0}, {"fv3", 0}, {"v3off", 1}, {"lp", 0}}},
        {"RING BELL", {{"mode", 1}, {"v1.pulse", 0}, {"v1.tri", 1}, {"v1.ring", 1}, {"v1.d", 10}, {"v1.s", 0}, {"v1.r", 9}, {"v3.pulse", 0},
                       {"v3.tri", 1}, {"v3.coarse", 19}, {"v3off", 1}, {"v2.pulse", 0}, {"v2.tri", 1}, {"v2.d", 9}, {"v2.s", 0}, {"lp", 0}}},
    };
    return p;
}

std::unique_ptr<Chip> makeSid(Type type)
{
    return std::make_unique<Sid>(type == Type::sid8580 ? reSIDfp::CSG8580 : reSIDfp::MOS6581);
}

}  // namespace chip
