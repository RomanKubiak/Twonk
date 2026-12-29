// The Casio chips, ported from MAME's devices by Devin Acker (BSD-3-Clause):
//   uPD933 - the CZ series' Phase Distortion chip
//   uPD931 - the MT-65 / CT-8000 home keyboards' chip (after Robin Whittle's notes)
// The sound generation is theirs, kept as it is; the host side (register protocol, IRQs,
// timers) is replaced by direct calls, and the work the keyboards' CPUs did - stepping the
// CZ's envelopes, writing the MT's waveforms - is done here.
#include "ChipCommon.hpp"

#include <array>
#include <climits>
#include <cstdint>
#include <deque>
#include <string>

/// @file ChipCasio.cpp
/// @brief The Casio chips: the uPD933 (CZ) and the uPD931 (MT-65).

namespace chip {
namespace {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using s8 = std::int8_t;
using s16 = std::int16_t;
using s32 = std::int32_t;

constexpr u32 bits(u32 x, int n, int len = 1) { return (x >> n) & ((1u << len) - 1u); }

const char* const offOn[] = {"OFF", "ON"};

// ================================================================================================
// uPD933 (CZ)
// ================================================================================================

/// @brief The uPD933's voices, as MAME has them (upd933.cpp), without the bus.
class Pd933 {
public:
    static constexpr unsigned NOTE_SHIFT = 9, PITCH_SHIFT = 20, PITCH_FINE_SHIFT = 12, VOLUME_SHIFT = 12;
    static constexpr unsigned ENV_DCA_SHIFT = 16, ENV_DCW_SHIFT = 16, ENV_DCO_SHIFT = 11;
    static constexpr double rate = 40000.0;

    struct Env {
        u8 direction = 0, sustain = 1;
        u32 rate = 0, target = 0, current = 0;
        void update()
        {
            if (current == target) return;
            if (!direction) current = (current > target || target - current <= rate) ? target : current + rate;
            else current = (current < target || current - target <= rate) ? target : current - rate;
        }
        bool done() const { return current == target; }
    };
    struct Voice {
        u8 wave[2] = {0, 0};
        u8 window = 0, ringMod = 0, pitchMod = 0, muteOther = 0;
        u16 pitch = 0;
        u32 position = 0, pitchStep = 0;
        u16 dcwLimit = 0;
        s16 pmLevel = 0;
    };

    Pd933()
    {
        for (int i = 0; i < 0x800; i++) cosine[i] = static_cast<u16>(0xfff * (1 - std::cos(2.0 * 3.141592653589793 * i / 0x7ff)) / 2);
        for (int i = 0; i < 0x80; i++) {   // A4 is note 62, 442 Hz
            const double freq = 442.0 * std::pow(2, (i - 62) / 12.0);
            pitchTable[i] = static_cast<u32>((1 << PITCH_SHIFT) * (freq * 0x800 / 40000));
        }
        for (int i = 0; i < 0x200; i++) pitchFine[i] = static_cast<u16>((1 << PITCH_FINE_SHIFT) * (std::pow(2, i / (12.0 * 0x200)) - 1));
        for (int i = 1; i < 0x200; i++) volume[i] = static_cast<u16>(std::pow(2 << VOLUME_SHIFT, i / 511.0));
        volume[0] = 0;
    }
    static u32 envRate(u8 data) { return (8u | (data & 7u)) << (data >> 3); }

    /// @brief One sample, every voice, in the order modulation needs.
    s32 sample()
    {
        s32 s = 0;
        static constexpr int order[] = {5, 0, 7, 2, 1, 4, 3, 6};
        for (int j : order) s += update(j);
        ++sampleCount;
        return std::clamp(s, -32768, 32767);
    }

    void updatePitchStep(int vnum)
    {
        Voice& voice = voices[vnum];
        const s32 p = s32(voice.pitch + (dco[vnum].current >> ENV_DCO_SHIFT)) + voice.pmLevel;
        u32 step = 0;
        if (p > 0 && p < (1 << 16)) {
            const u8 note = static_cast<u8>(p >> NOTE_SHIFT);
            const u16 fine = p & ((1 << NOTE_SHIFT) - 1);
            step = pitchTable[note];
            if (fine) step += (step >> PITCH_FINE_SHIFT) * pitchFine[fine];
        }
        voice.pitchStep = step;
        voice.dcwLimit = static_cast<u16>(0x400 - std::min(0x400U, (step >> (PITCH_SHIFT - 2))));
    }

    std::array<Voice, 8> voices{};
    std::array<Env, 8> dca{}, dcw{}, dco{};

private:
    s16 update(int vnum)
    {
        Voice& voice = voices[vnum];
        const u16 pos = static_cast<u16>(bits(voice.position, PITCH_SHIFT, 11));
        const u8 wave = static_cast<u8>(bits(voice.position, PITCH_SHIFT + 11));
        const u16 dcwv = std::min(u16(dcw[vnum].current >> ENV_DCW_SHIFT), voice.dcwLimit);
        const u16 pivot = static_cast<u16>(0x400 - dcwv);
        u16 phase = 0, window = 0;
        switch (voice.wave[wave] & 7) {
        case 0: phase = pos < pivot ? pos * 0x400 / pivot : 0x400 + (pos - pivot) * 0x400 / (0x800 - pivot); break;
        case 1:
            phase = (pos & 0x3ff) < pivot ? (pos & 0x3ff) * 0x400 / pivot : 0x3ff;
            phase |= (pos & 0x400);
            break;
        case 2: phase = pos < pivot * 2 ? pos * 0x800 / (pivot * 2) : 0x7ff; break;
        case 3: break;
        case 4: phase = pos < pivot ? pos * 0x800 / pivot : (pos - pivot) * 0x800 / (0x800 - pivot); break;
        case 5:
            if (pos < 0x400) phase = pos;
            else if (pos < (pivot + 0x400)) phase = 0x400 + (pos & 0x3ff) * 0x400 / pivot;
            else phase = 0x7ff;
            break;
        case 6:
            phase = pos + ((pos * dcwv) >> 6);
            phase &= 0x7ff;
            break;
        case 7: phase = (pos & 0x3ff) < pivot ? (pos & 0x3ff) * 0x400 / pivot : 0x7ff; break;
        }
        switch (voice.window & 7) {
        case 0: break;
        case 1: window = pos; break;
        case 2:
            window = (pos & 0x3ff) * 2;
            if (pos < 0x400) window ^= 0x7fe;
            break;
        case 3:
            if (pos >= 0x400) window = (pos & 0x3ff) * 2;
            break;
        case 4: window = pos < 0x400 ? pos * 2 : 0x7ff; break;
        default: window = (0x3ff ^ (pos & 0x3ff)) * 2; break;
        }
        s16 sample = static_cast<s16>(cosine[phase & 0x7ff]);
        if (window) sample = static_cast<s16>((s32)sample * (0x800 - window) / 0x800);
        const u16 vol = static_cast<u16>(std::min<u32>(dca[vnum].current >> ENV_DCA_SHIFT, 0x1ff));
        sample = static_cast<s16>(((s32)sample * volume[vol]) >> VOLUME_SHIFT);
        sample = static_cast<s16>(sample - volume[vol] / 2);
        if (voice.ringMod) sample = static_cast<s16>((s32)sample * lastSample / 0x1000);
        if (voice.muteOther) sample = static_cast<s16>(sample - lastSample);

        const u32 oldDco = dco[vnum].current;
        const s16 oldPm = voice.pmLevel;
        dca[vnum].update();
        dcw[vnum].update();
        dco[vnum].update();
        if (!(sampleCount & 7)) {
            switch (voice.pitchMod & 3) {
            default: voice.pmLevel = 0; break;
            case 2: voice.pmLevel = lastSample; break;
            case 3:
                noise = noise * 1664525u + 1013904223u;
                voice.pmLevel = static_cast<s16>((noise >> 16) & (32 << NOTE_SHIFT));
                break;
            }
        }
        if ((oldDco ^ dco[vnum].current) >> ENV_DCO_SHIFT || oldPm != voice.pmLevel) updatePitchStep(vnum);
        voice.position += voice.pitchStep;
        lastSample = sample;
        return sample;
    }

    u16 cosine[0x800];
    u32 pitchTable[0x80];
    u16 pitchFine[0x200];
    u16 volume[0x200];
    u32 sampleCount = 0, noise = 12345;
    s16 lastSample = 0;
};

// --- the CZ-101's voice data -------------------------------------------------------------------
//
// As the CZ-101 has it: LINE SELECT (1, 2, 1+2', 1+1'), RING and NOISE modulation of line 2,
// OCTAVE, DETUNE (sign, octave, note, fine) of line 2, VIBRATO (wave, delay, rate, depth); and
// for each line a waveform (two, alternating, if the second is set), DCW and DCA key follow,
// and three 8-step envelopes - DCO (pitch), DCW (waveshape), DCA (amplitude) - each step a
// rate and a level 0..99, with a sustain point and an end point.

const char* const czLineNames[] = {"1", "2", "1+2'", "1+1'"};
const char* const czWaveNames[] = {"SAW", "SQUARE", "PULSE", "DBL SINE", "SAW-PULSE", "RESO 1", "RESO 2", "RESO 3"};
const char* const czWave2Names[] = {"OFF", "SAW", "SQUARE", "PULSE", "DBL SINE", "SAW-PULSE", "RESO 1", "RESO 2", "RESO 3"};
const char* const czOctNames[] = {"-1", "0", "+1"};
const char* const czSignNames[] = {"+", "-"};
const char* const czVibNames[] = {"TRIANGLE", "SAW UP", "SAW DOWN", "SQUARE"};
const char* const czSusNames[] = {"NONE", "1", "2", "3", "4", "5", "6", "7", "8"};
const char* const czEndNames[] = {"1", "2", "3", "4", "5", "6", "7", "8"};
const char* const czEnvNames[3] = {"dco", "dcw", "dca"};

}  // namespace

const char* const* czWaveformNames() { return czWaveNames; }

namespace {

const std::vector<ParamSpec>& czSpecs()
{
    static const std::vector<ParamSpec> s = [] {
        std::vector<ParamSpec> v = {
            {"line", "LINE SELECT", "LINE", 0, 3, 2, czLineNames}, {"ring", "RING", "MODULATION", 0, 1, 0, offOn},
            {"noise", "NOISE", "MODULATION", 0, 1, 0, offOn},      {"octave", "OCTAVE", "LINE", 0, 2, 1, czOctNames},
            {"dtsign", "DETUNE +/-", "DETUNE", 0, 1, 0, czSignNames}, {"dtoct", "DT OCTAVE", "DETUNE", 0, 3, 0},
            {"dtnote", "DT NOTE", "DETUNE", 0, 11, 0},             {"dtfine", "DT FINE", "DETUNE", 0, 60, 4},
            {"vibwave", "VIB WAVE", "VIBRATO", 0, 3, 0, czVibNames}, {"vibdelay", "VIB DELAY", "VIBRATO", 0, 99, 30},
            {"vibrate", "VIB RATE", "VIBRATO", 0, 99, 50},         {"vibdepth", "VIB DEPTH", "VIBRATO", 0, 99, 0},
        };
        // a brassy start: the DCA up and held, the DCW opening and closing a little
        //                          rates                         levels                    sus end
        static const int dco[18] = {99, 0, 0, 0, 0, 0, 0, 0, /**/ 0, 0, 0, 0, 0, 0, 0, 0, /**/ 0, 0};
        static const int dcw[18] = {75, 45, 55, 0, 0, 0, 0, 0, /**/ 70, 40, 0, 0, 0, 0, 0, 0, /**/ 2, 2};
        static const int dca[18] = {90, 50, 55, 0, 0, 0, 0, 0, /**/ 99, 85, 0, 0, 0, 0, 0, 0, /**/ 2, 2};
        static const int* envs[3] = {dco, dcw, dca};
        static std::deque<std::string> keys;
        const auto key = [](std::string k) { keys.push_back(std::move(k)); return keys.back().c_str(); };
        for (int l = 0; l < 2; ++l) {
            static const char* groups[2][4] = {{"LINE 1", "DCO 1", "DCW 1", "DCA 1"}, {"LINE 2", "DCO 2", "DCW 2", "DCA 2"}};
            const std::string p = "l" + std::to_string(l + 1) + ".";
            v.push_back({key(p + "wave1"), "WAVE 1", groups[l][0], 0, 7, 0, czWaveNames});
            v.push_back({key(p + "wave2"), "WAVE 2", groups[l][0], 0, 8, 0, czWave2Names});
            v.push_back({key(p + "dcwkf"), "DCW KEY FOLLOW", groups[l][2], 0, 9, 2});
            v.push_back({key(p + "dcakf"), "DCA KEY FOLLOW", groups[l][3], 0, 9, 1});
            for (int e = 0; e < 3; ++e) {
                const std::string q = p + czEnvNames[e] + ".";
                for (int i = 0; i < 8; ++i) v.push_back({key(q + "r" + std::to_string(i + 1)), "RATE", groups[l][e + 1], 0, 99, envs[e][i]});
                for (int i = 0; i < 8; ++i) v.push_back({key(q + "l" + std::to_string(i + 1)), "LEVEL", groups[l][e + 1], 0, 99, envs[e][8 + i]});
                v.push_back({key(q + "sus"), "SUSTAIN", groups[l][e + 1], 0, 8, envs[e][16], czSusNames});
                v.push_back({key(q + "end"), "END", groups[l][e + 1], 0, 7, envs[e][17], czEndNames});
            }
        }
        return v;
    }();
    return s;
}

}  // namespace

int czLineBase(int line) { return 12 + line * 58; }
int czEnvBase(int line, int env) { return czLineBase(line) + 4 + env * 18; }

namespace {

enum CzG { czLineP, czRing, czNoise, czOctave, czDtSign, czDtOct, czDtNote, czDtFine, czVibWave, czVibDelay, czVibRate, czVibDepth };
constexpr int czParamCount = 12 + 2 * 58;

/// The CZ as a player. A note plays on one chip voice (lines 1 or 2: 8 at once) or on a pair
/// (1+2', 1+1': 4 at once), the second line detuned, and - as the CZ-101's MODULATION keys
/// do - ring-modulated by the first and/or pitch-modulated by noise. Its envelopes are stepped
/// here, as the CZ's processor did: each step a rate and a level the chip slides to by itself
/// (DCA, DCW) or a pitch offset moved here (DCO), holding at the sustain point while the key is
/// down, going on from it at key-off, and stopping at the end point.
class Cz : public Chip {
public:
    Cz() : v(defaults(czSpecs())) {}
    int voices() const override { return lines() == 1 ? 8 : 4; }
    void setRate(double r) override
    {
        rate = r;
        rs.configure(Pd933::rate, r);
    }
    void setParam(int index, int value) override
    {
        if (index < 0 || index >= czParamCount) return;
        const int before = v[czLineP];
        v[static_cast<std::size_t>(index)] = value;
        if (index == czLineP && (value == 0 || value == 1) != (before == 0 || before == 1))
            for (int c = 0; c < 8; ++c) silence(c);   // one line to two or back: everything off
        dirty = true;
    }
    void noteOn(int voice, int note, int velocity) override
    {
        if (voice < 0 || voice >= voices()) return;
        Note& n = notes[static_cast<std::size_t>(voice)];
        n.note = note;
        n.velocity = velocity;
        n.gate = true;
        n.age = 0.0;
        for (int k = 0; k < lines(); ++k) {
            const int c = chipVoice(voice, k);
            chip.voices[c].position = 0;
            setWaves(c, k);
            Line& ln = state[static_cast<std::size_t>(c)];
            ln.line = lineParams(k);
            ln.note = &n;
            for (int e = 0; e < 3; ++e) start(c, e, 0);
        }
    }
    void noteOff(int voice) override
    {
        if (voice < 0 || voice >= voices()) return;
        notes[static_cast<std::size_t>(voice)].gate = false;
        for (int k = 0; k < lines(); ++k) {
            const int c = chipVoice(voice, k);
            for (int e = 0; e < 3; ++e) {   // from the sustain point on, or nothing if it has none
                const int sus = p(czEnvBase(state[static_cast<std::size_t>(c)].line, e) + 16);
                Env& env = state[static_cast<std::size_t>(c)].env[e];
                if (sus > 0 && env.step < sus) start(c, e, sus);
                else if (sus > 0 && env.step == sus - 1) start(c, e, sus);
            }
        }
    }
    void render(float* left, float* right, unsigned int frames) override
    {
        for (unsigned int done = 0; done < frames;) {
            const unsigned int k = std::min(64u, frames - done);
            control(k / (rate > 0 ? rate : 48000.0));
            rs.run(left + done, right + done, k, [this](float& l, float& r) { l = r = chip.sample() * (4.0f / 32768.0f); });
            done += k;
        }
    }

private:
    struct Note {
        int note = 60, velocity = 100;
        bool gate = false;
        double age = 0.0;   ///< seconds since it started, for the vibrato's delay
    };
    struct Env {
        int step = 0;
        bool holding = false;   ///< at the sustain point, or past the end
        double from = 0.0, value = 0.0, target = 0.0, seconds = 0.0, t = 0.0;   // the DCO's, here
    };
    struct Line {
        int line = 0;   ///< whose parameters it plays (line 1's in 1+1')
        Note* note = nullptr;
        std::array<Env, 3> env{};
    };
    int p(int i) const { return v[static_cast<std::size_t>(i)]; }
    int lines() const { return v[czLineP] <= 1 ? 1 : 2; }
    /// @brief Whose parameters line @p k of a note plays.
    int lineParams(int k) const
    {
        switch (v[czLineP]) {
        case 0: return 0;
        case 1: return 1;
        case 2: return k;   // 1+2'
        default: return 0;  // 1+1'
        }
    }
    int chipVoice(int voice, int k) const
    {
        static constexpr int pairs[4][2] = {{5, 0}, {7, 2}, {1, 4}, {3, 6}};
        return lines() == 1 ? voice : pairs[voice & 3][k];
    }
    void silence(int c)
    {
        chip.dca[c].target = 0;
        chip.dca[c].direction = 1;
        chip.dca[c].rate = Pd933::envRate(120);
        chip.voices[c].ringMod = chip.voices[c].muteOther = 0;
        chip.voices[c].pitchMod = 0;
    }
    void setWaves(int c, int k)
    {
        static constexpr u8 waves[9] = {0, 1, 2, 4, 5, 6, 6, 6};
        static constexpr u8 windows[8] = {0, 0, 0, 0, 0, 1, 2, 3};
        const int base = czLineBase(lineParams(k));
        Pd933::Voice& voice = chip.voices[c];
        const int w1 = p(base) & 7, w2 = p(base + 1);
        voice.wave[0] = waves[w1];
        voice.wave[1] = w2 ? waves[(w2 - 1) & 7] : voice.wave[0];
        voice.window = windows[w1];
        // the MODULATION keys act on line 2: ring (by line 1) and noise
        const bool second = lines() == 2 && k == 1;
        voice.ringMod = second && v[czRing];
        voice.muteOther = 0;
        voice.pitchMod = second && v[czNoise] ? 3 : 0;
    }
    static u8 code(int r) { return static_cast<u8>(std::clamp(24 + r, 0, 127)); }
    static double seconds(int r) { return 0.001 * std::pow(20000.0, (99 - r) / 99.0); }
    /// @brief Start step @p s of envelope @p e (0 DCO, 1 DCW, 2 DCA) of chip voice @p c.
    void start(int c, int e, int s)
    {
        Line& ln = state[static_cast<std::size_t>(c)];
        const int base = czEnvBase(ln.line, e);
        const int end = p(base + 17);
        Env& env = ln.env[static_cast<std::size_t>(e)];
        env.step = std::min(s, 7);
        env.holding = false;
        const int noteNum = ln.note ? ln.note->note : 60;
        const double vel = ln.note ? 0.4 + 0.6 * ln.note->velocity / 127.0 : 1.0;
        int r = p(base + env.step), level = p(base + 8 + env.step);
        if (e == 2) {   // DCA key follow: higher notes run their steps faster
            r = std::clamp(r + p(czLineBase(ln.line) + 3) * (noteNum - 60) / 12, 0, 99);
            Pd933::Env& a = chip.dca[c];
            // the chip's volume is logarithmic, 511 steps over about 78 dB: half a dB a level
            const double steps = (99 - level) * 0.5 * 6.55 + (1.0 - vel) / 0.6 * 12.0 * 6.55;
            const u32 index = level <= 0 ? 0u : static_cast<u32>(std::clamp(508.0 - steps, 0.0, 508.0));
            a.target = index << Pd933::ENV_DCA_SHIFT;
            a.direction = a.target < a.current;
            a.rate = Pd933::envRate(code(r));
        } else if (e == 1) {   // DCW key follow: higher notes get less of it
            const double kf = std::clamp(1.0 - p(czLineBase(ln.line) + 2) * (noteNum - 48) / (9.0 * 48.0), 0.2, 1.0);
            Pd933::Env& w = chip.dcw[c];
            w.target = static_cast<u32>(std::lround(level * 127.0 / 99.0 * kf)) << (Pd933::ENV_DCW_SHIFT + 3);
            w.direction = w.target < w.current;
            w.rate = Pd933::envRate(code(r));
        } else {   // DCO: a pitch offset, up to an octave, moved here
            env.from = env.value;
            env.target = level * 12.0 / 99.0;
            env.seconds = seconds(r);
            env.t = 0.0;
        }
        (void)end;
    }
    bool arrived(int c, int e) const
    {
        const Env& env = state[static_cast<std::size_t>(c)].env[static_cast<std::size_t>(e)];
        if (e == 2) return chip.dca[c].done();
        if (e == 1) return chip.dcw[c].done();
        return env.t >= env.seconds;
    }
    /// @brief Every 64 output frames: steps that have arrived move on; pitch, detune, vibrato.
    void control(double dt)
    {
        if (dirty) {
            dirty = false;
            for (int n = 0; n < voices(); ++n)
                for (int k = 0; k < lines(); ++k) setWaves(chipVoice(n, k), k);
        }
        const double detune = (v[czDtSign] ? -1.0 : 1.0) * (v[czDtOct] * 12 + v[czDtNote] + v[czDtFine] / 60.0);
        for (int n = 0; n < voices(); ++n) {
            Note& note = notes[static_cast<std::size_t>(n)];
            note.age += dt;
            // the vibrato, faded in after its delay
            vibPhase[static_cast<std::size_t>(n)] += dt * (0.3 + v[czVibRate] * 0.12);
            double ph = vibPhase[static_cast<std::size_t>(n)];
            ph -= std::floor(ph);
            double wave = 0.0;
            switch (v[czVibWave]) {
            case 0: wave = 4.0 * std::fabs(ph - 0.5) - 1.0; break;
            case 1: wave = 2.0 * ph - 1.0; break;
            case 2: wave = 1.0 - 2.0 * ph; break;
            default: wave = ph < 0.5 ? 1.0 : -1.0; break;
            }
            const double delay = v[czVibDelay] * 0.03;
            const double fade = std::clamp((note.age - delay) / 0.3, 0.0, 1.0);
            const double vib = wave * v[czVibDepth] / 99.0 * 1.5 * fade;
            for (int k = 0; k < lines(); ++k) {
                const int c = chipVoice(n, k);
                Line& ln = state[static_cast<std::size_t>(c)];
                for (int e = 0; e < 3; ++e) {
                    Env& env = ln.env[static_cast<std::size_t>(e)];
                    if (e == 0 && env.seconds > 0.0) {
                        env.t += dt;
                        env.value = env.from + (env.target - env.from) * std::min(1.0, env.t / env.seconds);
                    } else if (e == 0) {
                        env.value = env.target;
                    }
                    if (env.holding || !arrived(c, e)) continue;
                    const int base = czEnvBase(ln.line, e);
                    const int sus = p(base + 16), end = p(base + 17);
                    if (env.step >= end || env.step >= 7) env.holding = true;              // at the end
                    else if (note.gate && sus > 0 && env.step == sus - 1) env.holding = true;   // sustaining
                    else start(c, e, env.step + 1);
                }
                const double second = lines() == 2 && k == 1 ? detune : 0.0;
                const double chipNote = note.note + (v[czOctave] - 1) * 12 - 7.0 - 0.0784 + second + vib + ln.env[0].value;
                chip.voices[c].pitch = static_cast<u16>(std::clamp(chipNote, 1.0, 126.0) * 512.0);
                chip.updatePitchStep(c);
            }
        }
    }

    Pd933 chip;
    std::vector<int> v;
    std::array<Note, 8> notes{};
    std::array<Line, 8> state{};
    std::array<double, 8> vibPhase{};
    Resampler rs;
    double rate = 0.0;
    bool dirty = true;
};


// ================================================================================================
// uPD931 (MT-65)
// ================================================================================================

/// @brief The uPD931's voices and envelopes, as MAME has them (upd931.cpp), without the bus.
class Pd931 {
public:
    static constexpr unsigned PITCH_SHIFT = 15, VOLUME_SHIFT = 15;
    static constexpr unsigned VOLUME_MAX = (0xffu << VOLUME_SHIFT);
    static constexpr unsigned RETRIG_SAMPLES = 0x60000 / 8;
    static constexpr double rate = 4946864.0 / 8.0;
    enum { FLAG_DECAY1 = 0, FLAG_ATTACK2 = 3, FLAG_ATTACK1 = 6, FLAG_DECAY2_LEVEL = 9, FLAG_DECAY2 = 10, FLAG_RETRIGGER = 11,
           FLAG_ENV_SPLIT = 12, FLAG_ATTACK2_B = 13, FLAG_ATTACK2_A = 14, FLAG_DECAY2_DISABLE = 15, FLAG_ENV_SHIFT = 16,
           FLAG_MIRROR = 19, FLAG_INVERT = 20, FLAG_MODE_B = 21, FLAG_MODE_A = 23 };
    enum { ENV_IDLE, ENV_ATTACK1, ENV_ATTACK2, ENV_DECAY1, ENV_DECAY2, ENV_RELEASE };
    struct Voice {
        u16 pitch = 0;
        u32 pitchCounter = 0;
        s8 timbreShift = 0;
        u8 wavePos = 0;
        s8 waveOut[2] = {0, 0};
        u8 envState = ENV_IDLE;
        u32 envCounter = 0;
        u32 envLevel[2] = {0, 0};
        u8 forceRelease = 0;
    };

    void noteOn(Voice& voice)
    {
        voice.pitchCounter = 0;
        voice.wavePos = 0xff;
        voice.waveOut[0] = voice.waveOut[1] = 0;
        voice.envState = ENV_ATTACK1;
        voice.envCounter = 0;
        retrig = 0;
    }
    s32 sample()
    {
        if (++retrig >= RETRIG_SAMPLES) {   // the mandolin's repeat
            retrig = 0;
            if (bits(flags, FLAG_RETRIGGER))
                for (Voice& v : voices)
                    if (v.envState == ENV_DECAY1 || v.envState == ENV_DECAY2) v.envState = ENV_ATTACK1, v.envCounter = 0;
        }
        s32 s = 0;
        for (Voice& v : voices) {
            if (v.envState == ENV_IDLE) continue;
            updateEnv(v);
            updateWave(v);
            s += v.waveOut[0] * s32(v.envLevel[0] >> VOLUME_SHIFT);
            s += v.waveOut[1] * s32(v.envLevel[1] >> VOLUME_SHIFT);
        }
        return std::clamp(s, -65536, 65535);
    }

    std::array<Voice, 8> voices{};
    u8 wave[2][16] = {};
    u8 sustain = 0, reverb = 0;
    u32 flags = 0;

private:
    void updateEnv(Voice& voice)
    {
        const unsigned shift = bits(flags, FLAG_ENV_SHIFT, 2);
        switch (voice.envState) {
        case ENV_ATTACK1: {
            static const u16 rates[] = {0, 2048, 512, 256, 160, 80, 32, 8};
            const u8 val = static_cast<u8>(bits(flags, FLAG_ATTACK1, 3));
            u32 r;
            if (val == 0) r = VOLUME_MAX;
            else if (val < 4 && voice.envCounter >= (0xe0u << VOLUME_SHIFT)) r = 160u << shift;
            else r = u32(rates[val]) << shift;
            voice.envCounter = std::min(voice.envCounter + r, VOLUME_MAX);
            voice.envLevel[0] = bits(flags, FLAG_ATTACK2_A) ? 0 : voice.envCounter;
            voice.envLevel[1] = voice.envCounter;
            if (voice.envCounter >= VOLUME_MAX) voice.envCounter = 0, voice.envState = ENV_ATTACK2;
            break;
        }
        case ENV_ATTACK2: {
            static const u32 rates[] = {0, 2048, 256, 128, 64, 32, 16, 8};
            const u8 val = static_cast<u8>(bits(flags, FLAG_ATTACK2, 3));
            const u32 r = val == 0 ? VOLUME_MAX : rates[val] << shift;
            voice.envCounter = std::min(voice.envCounter + r, VOLUME_MAX);
            if (bits(flags, FLAG_ATTACK2_A)) voice.envLevel[0] = voice.envCounter;
            if (bits(flags, FLAG_ATTACK2_B)) voice.envLevel[1] = VOLUME_MAX - voice.envCounter;
            if (voice.envCounter >= VOLUME_MAX) voice.envState = ENV_DECAY1;
            break;
        }
        case ENV_DECAY1: {
            static const u32 rates[] = {2048, 640, 160, 32, 16, 8, 2, 0};
            const u32 r = rates[bits(flags, FLAG_DECAY1, 3)] << shift;
            if (voice.envCounter < r) voice.envCounter = 0, voice.envState = ENV_IDLE;
            else voice.envCounter -= r;
            voice.envLevel[0] = voice.envCounter;
            if (voice.envLevel[1]) voice.envLevel[1] = voice.envCounter;
            if (!bits(flags, FLAG_DECAY2_DISABLE)) {
                const u32 level = bits(flags, FLAG_DECAY2_LEVEL) ? 0x40 : 0x80;
                if (voice.envCounter < (level << VOLUME_SHIFT)) voice.envState = ENV_DECAY2;
            }
            break;
        }
        case ENV_DECAY2: {
            u32 r;
            if (reverb && voice.envCounter < (0x20u << VOLUME_SHIFT)) r = 1u << shift;
            else if (bits(flags, FLAG_DECAY2)) r = 3u << shift;
            else r = 6u << shift;
            if (voice.envCounter < r) voice.envCounter = 0, voice.envState = ENV_IDLE;
            else voice.envCounter -= r;
            voice.envLevel[0] = voice.envCounter;
            if (voice.envLevel[1]) voice.envLevel[1] = voice.envCounter;
            break;
        }
        case ENV_RELEASE: {
            u32 r = 512u << shift;
            if (!voice.forceRelease) {
                if (reverb && voice.envCounter < (0x20u << VOLUME_SHIFT)) r = 1u << shift;
                else if (sustain == 1) r = 16u << shift;
                else if (sustain == 2) r = 12u << shift;
            }
            if (voice.envCounter < r) voice.envCounter = 0, voice.envState = ENV_IDLE;
            else voice.envCounter -= r;
            voice.envLevel[0] = std::min(voice.envLevel[0], voice.envCounter);
            voice.envLevel[1] = std::min(voice.envLevel[1], voice.envCounter);
            break;
        }
        default: break;
        }
    }
    void updateWave(Voice& voice)
    {
        voice.pitchCounter += voice.pitch;
        const u8 cycle = static_cast<u8>(bits(voice.pitchCounter, PITCH_SHIFT + 4, 2));
        u8 pos = static_cast<u8>(bits(voice.pitchCounter, PITCH_SHIFT - voice.timbreShift, 4 + voice.timbreShift));
        if (pos == voice.wavePos || pos >= 0x10) return;
        voice.wavePos = pos;
        if (bits(flags, FLAG_MIRROR) && bits(cycle, 0)) pos ^= 0xf;
        const unsigned mode[] = {bits(flags, FLAG_MODE_A, 2), bits(flags, FLAG_MODE_B, 2)};
        static const u8 mask[] = {0xf, 0x5, 0x1, 0x3};
        static const s8 steps[] = {0, 1, 2, 2, 4, 4, 8, 8, 0, -1, -2, -2, -4, -4, -8, -8};
        for (int i = 0; i < 2; i++) {
            if (!bits(mask[mode[i]], cycle)) continue;
            s8 st = steps[wave[i][pos] & 0xf];
            if (bits(flags, FLAG_INVERT) && bits(cycle, 0)) st = static_cast<s8>(-st);
            const int out = (voice.waveOut[i] + st) & 0x3f;
            voice.waveOut[i] = static_cast<s8>(out >= 0x20 ? out - 0x40 : out);   // sign-extended from 6 bits
        }
    }
    u32 retrig = 0;
};

const char* const mtWaves[] = {"SINE", "TRIANGLE", "SAW", "SQUARE", "PULSE 25%", "PULSE 12%", "ORGAN", "REED", "HOLLOW", "BELL", "OFF"};
const char* const mtCycles[] = {"EVERY", "1 OF 2", "1 OF 4", "2 OF 4"};
const char* const mtSustain[] = {"OFF", "LONG", "SHORT"};
const char* const mtShift[] = {"x1", "x2", "x4", "x8"};

enum MtP {
    mtWaveA, mtWaveB, mtModeA, mtModeB, mtMirror, mtInvert, mtKeyScale,
    mtAttack1, mtAttack2, mtDecay1, mtDecay2Off, mtDecay2Slow, mtDecay2Low, mtFadeA, mtFadeB, mtEnvShift,
    mtRetrigger, mtSustainP, mtReverb, mtParamCount
};

const std::vector<ParamSpec>& mtSpecs()
{
    static const std::vector<ParamSpec> s = {
        {"wavea", "WAVE A", "WAVES", 0, 10, 2, mtWaves},     {"waveb", "WAVE B", "WAVES", 0, 10, 0, mtWaves},
        {"modea", "A CYCLES", "WAVES", 0, 3, 0, mtCycles},   {"modeb", "B CYCLES", "WAVES", 0, 3, 1, mtCycles},
        {"mirror", "MIRROR", "WAVES", 0, 1, 0, offOn},       {"invert", "INVERT", "WAVES", 0, 1, 0, offOn},
        {"keyscale", "KEY SCALE", "WAVES", 0, 1, 0, offOn},
        {"attack1", "ATTACK 1", "ENVELOPE", 0, 7, 1},        {"attack2", "ATTACK 2", "ENVELOPE", 0, 7, 0},
        {"decay1", "DECAY 1", "ENVELOPE", 0, 7, 4},          {"d2off", "DECAY 2", "ENVELOPE", 0, 1, 1, offOn},
        {"d2slow", "D2 SLOW", "ENVELOPE", 0, 1, 0, offOn},   {"d2low", "D2 AT 1/4", "ENVELOPE", 0, 1, 0, offOn},
        {"fadea", "A FADES IN", "ENVELOPE", 0, 1, 0, offOn}, {"fadeb", "B FADES OUT", "ENVELOPE", 0, 1, 0, offOn},
        {"envshift", "ENV SPEED", "ENVELOPE", 0, 3, 0, mtShift},
        {"retrig", "MANDOLIN", "EFFECTS", 0, 1, 0, offOn},  {"sustain", "SUSTAIN", "EFFECTS", 0, 2, 1, mtSustain},
        {"reverb", "REVERB", "EFFECTS", 0, 1, 0, offOn},
    };
    return s;
}

/// @brief A 16-step wave in the uPD931's coding: each step a change of 0, 1, 2, 4 or 8 up or
///        down (4 bits: 1-7 up, 9-15 down), following @p shape as closely as the steps allow.
void codeWave(int shape, u8 (&out)[16])
{
    if (shape >= 10) {   // OFF
        for (u8& c : out) c = 0;
        return;
    }
    const auto target = [shape](int i) {
        const double ph = i / 16.0, tau = 6.283185307179586;
        switch (shape) {
        case 0: return std::sin(tau * ph);
        case 1: return ph < 0.25 ? 4 * ph : ph < 0.75 ? 2 - 4 * ph : 4 * ph - 4;
        case 2: return ph < 0.5 ? 2 * ph : 2 * ph - 2;
        case 3: return ph < 0.5 ? 1.0 : -1.0;
        case 4: return ph < 0.25 ? 1.0 : -0.35;
        case 5: return ph < 0.125 ? 1.0 : -0.15;
        case 6: return (std::sin(tau * ph) + 0.5 * std::sin(2 * tau * ph) + 0.3 * std::sin(4 * tau * ph)) / 1.4;
        case 7: return std::tanh(3.0 * std::sin(tau * ph)) * 0.9 + 0.2 * std::sin(3 * tau * ph);
        case 8: return (std::sin(tau * ph) + 0.6 * std::sin(3 * tau * ph)) / 1.3;
        default: return (std::sin(tau * ph) + 0.7 * std::sin(5 * tau * ph)) / 1.5;
        }
    };
    static constexpr int sizes[] = {0, 1, 2, 4, 8};
    static constexpr u8 up[] = {0, 1, 2, 4, 6}, down[] = {0, 9, 10, 12, 14};
    int level = 0;
    for (int i = 0; i < 16; ++i) {
        // aim at the next step's level, and on the last step back to where it began
        const int want = i == 15 ? 0 : static_cast<int>(std::lround(target(i + 1) * 20.0 - target(0) * 20.0));
        const int delta = want - level;
        int best = 0;
        for (int k = 1; k < 5; ++k)
            if (std::abs(std::abs(delta) - sizes[k]) < std::abs(std::abs(delta) - sizes[best])) best = k;
        out[i] = delta >= 0 ? up[best] : down[best];
        level += delta >= 0 ? sizes[best] : -sizes[best];
    }
}

/// The MT-65's chip as a player: eight voices sharing one tone (its waves, cycles and
/// envelope); pitch set directly from the note, so it reaches past the chip's C1-C7.
class Mt : public Chip {
public:
    Mt() : v(defaults(mtSpecs())) {}
    int voices() const override { return 8; }
    void setRate(double r) override { step = Pd931::rate / r; }
    void setParam(int index, int value) override
    {
        if (index < 0 || index >= mtParamCount) return;
        v[static_cast<std::size_t>(index)] = value;
        dirty = true;
    }
    void noteOn(int voice, int note, int velocity) override
    {
        if (voice < 0 || voice >= 8) return;
        if (dirty) apply();
        Pd931::Voice& k = chip.voices[voice];
        const double hz = noteHz(note);
        k.pitch = static_cast<u16>(std::clamp((1 << Pd931::PITCH_SHIFT) * (hz * 16.0 / Pd931::rate), 0.0, 65535.0));
        // key scaling: lower notes play a narrower wave, as setting bit 3 of the octave did
        k.timbreShift = static_cast<s8>(v[mtKeyScale] ? std::clamp(3 - (note - 36) / 12, 0, 3) : 0);
        k.forceRelease = 0;
        velocities[static_cast<std::size_t>(voice)] = velocity;
        chip.noteOn(k);
    }
    void noteOff(int voice) override
    {
        if (voice < 0 || voice >= 8) return;
        chip.voices[voice].envState = chip.voices[voice].envState == Pd931::ENV_IDLE ? Pd931::ENV_IDLE : Pd931::ENV_RELEASE;
    }
    void render(float* left, float* right, unsigned int frames) override
    {
        if (dirty) apply();
        // from the chip's 618 kHz by averaging each output sample's span of it
        for (unsigned int i = 0; i < frames; ++i) {
            acc += step;
            const int n = static_cast<int>(acc);
            acc -= n;
            s32 sum = 0;
            for (int k = 0; k < n; ++k) sum += chip.sample();
            const float s = n > 0 ? static_cast<float>(sum) / (n * 65536.0f) : 0.0f;
            // a gentle DC blocker: the waves' deltas need not sum to nothing
            dc = s - last + 0.999f * dc;
            last = s;
            left[i] = right[i] = dc * 3.0f;
        }
    }

private:
    void apply()
    {
        dirty = false;
        codeWave(v[mtWaveA], chip.wave[0]);
        codeWave(v[mtWaveB], chip.wave[1]);
        u32 f = 0;
        f |= u32(v[mtDecay1] & 7) << Pd931::FLAG_DECAY1;
        f |= u32(v[mtAttack2] & 7) << Pd931::FLAG_ATTACK2;
        f |= u32(v[mtAttack1] & 7) << Pd931::FLAG_ATTACK1;
        f |= u32(v[mtDecay2Low]) << Pd931::FLAG_DECAY2_LEVEL;
        f |= u32(v[mtDecay2Slow] ? 0 : 1) << Pd931::FLAG_DECAY2;
        f |= u32(v[mtRetrigger]) << Pd931::FLAG_RETRIGGER;
        f |= u32(v[mtFadeB]) << Pd931::FLAG_ATTACK2_B;
        f |= u32(v[mtFadeA]) << Pd931::FLAG_ATTACK2_A;
        f |= u32(v[mtDecay2Off] ? 0 : 1) << Pd931::FLAG_DECAY2_DISABLE;
        f |= u32(v[mtEnvShift] & 3) << Pd931::FLAG_ENV_SHIFT;
        f |= u32(v[mtMirror]) << Pd931::FLAG_MIRROR;
        f |= u32(v[mtInvert]) << Pd931::FLAG_INVERT;
        f |= u32(v[mtModeB] & 3) << Pd931::FLAG_MODE_B;
        f |= u32(v[mtModeA] & 3) << Pd931::FLAG_MODE_A;
        chip.flags = f;
        chip.sustain = static_cast<u8>(v[mtSustainP]);
        chip.reverb = static_cast<u8>(v[mtReverb]);
    }

    Pd931 chip;
    std::vector<int> v;
    std::array<int, 8> velocities{};
    double step = 12.9, acc = 0.0;
    float dc = 0.0f, last = 0.0f;
    bool dirty = true;
};

}  // namespace

const std::vector<ParamSpec>& casioParams(Type type)
{
    static const std::vector<ParamSpec> none;
    return type == Type::cz ? czSpecs() : type == Type::mt65 ? mtSpecs() : none;
}

const std::vector<Preset>& casioPresets(Type type)
{
    static const std::vector<Preset> cz = {
        {"BRASS 1+2'", {}},
        {"RESO BASS", {{"line", 0}, {"l1.wave1", 5}, {"l1.dcw.r1", 99}, {"l1.dcw.l1", 95}, {"l1.dcw.r2", 50}, {"l1.dcw.l2", 10}, {"l1.dcw.sus", 0},
                       {"l1.dcw.end", 1}, {"l1.dca.r1", 99}, {"l1.dca.r2", 45}, {"l1.dca.l2", 40}, {"l1.dca.sus", 0}, {"l1.dca.r3", 60}, {"l1.dca.end", 2}, {"l1.dcwkf", 0}}},
        {"RING BELL", {{"line", 2}, {"ring", 1}, {"l1.wave1", 3}, {"l2.wave1", 0}, {"dtoct", 1}, {"dtnote", 7}, {"l1.dca.r1", 99}, {"l2.dca.r1", 99},
                       {"l1.dca.r2", 30}, {"l1.dca.l2", 0}, {"l1.dca.sus", 0}, {"l1.dca.end", 1}, {"l2.dca.r2", 25}, {"l2.dca.l2", 0}, {"l2.dca.sus", 0}, {"l2.dca.end", 1}}},
        {"NOISE SNARE", {{"line", 2}, {"noise", 1}, {"l2.wave1", 1}, {"l1.dca.r1", 99}, {"l1.dca.r2", 60}, {"l1.dca.l2", 0}, {"l1.dca.sus", 0}, {"l1.dca.end", 1},
                         {"l2.dca.r1", 99}, {"l2.dca.r2", 55}, {"l2.dca.l2", 0}, {"l2.dca.sus", 0}, {"l2.dca.end", 1}, {"l2.dcw.l1", 99}}},
        {"STRINGS 1+1'", {{"line", 3}, {"dtfine", 12}, {"l1.dca.r1", 55}, {"l1.dca.r3", 45}, {"l1.dcw.l1", 45}, {"l1.dcw.l2", 35}, {"vibdepth", 12}}},
        {"SQUARE LEAD", {{"line", 0}, {"l1.wave1", 1}, {"l1.dcw.l1", 60}, {"l1.dcw.l2", 50}, {"vibdepth", 20}, {"vibdelay", 20}}},
        {"RESO SWEEP", {{"line", 0}, {"l1.wave1", 6}, {"l1.dcw.r1", 40}, {"l1.dcw.l1", 99}, {"l1.dcw.r2", 30}, {"l1.dcw.l2", 20}}},
        {"PITCH DROP", {{"line", 0}, {"l1.wave1", 4}, {"l1.dco.r1", 99}, {"l1.dco.l1", 99}, {"l1.dco.r2", 70}, {"l1.dco.l2", 0}, {"l1.dco.end", 1}}},
    };
    static const std::vector<Preset> mt = {
        {"ELEC ORGAN", {}},
        {"PIANO", {{"wavea", 6}, {"waveb", 2}, {"attack1", 0}, {"decay1", 3}, {"d2off", 1}, {"modeb", 2}}},
        {"FLUTE", {{"wavea", 0}, {"waveb", 10}, {"attack1", 3}, {"decay1", 7}, {"sustain", 1}}},
        {"MANDOLIN", {{"wavea", 7}, {"retrig", 1}, {"decay1", 2}}},
        {"CLARINET", {{"wavea", 3}, {"waveb", 8}, {"attack1", 2}, {"decay1", 7}, {"modeb", 3}}},
        {"VIBRAPHONE", {{"wavea", 9}, {"waveb", 0}, {"decay1", 4}, {"d2slow", 1}, {"reverb", 1}, {"fadeb", 1}, {"attack2", 3}}},
        {"BRASS", {{"wavea", 2}, {"waveb", 4}, {"attack1", 3}, {"fadea", 1}, {"attack2", 4}, {"decay1", 7}}},
    };
    static const std::vector<Preset> none;
    return type == Type::cz ? cz : type == Type::mt65 ? mt : none;
}

std::unique_ptr<Chip> makeCasio(Type type)
{
    if (type == Type::cz) return std::make_unique<Cz>();
    if (type == Type::mt65) return std::make_unique<Mt>();
    return nullptr;
}

}  // namespace chip
