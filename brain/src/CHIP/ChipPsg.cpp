// The square-wave and wavetable chips: the AY-3-8910 / YM2149 through ayumi (MIT), and the
// SN76489, the NES 2A03, the Game Boy, POKEY and the SCC through blargg's Game_Music_Emu
// (LGPL). They have little more than a pitch and a volume per channel, so they are played as
// their music drivers did: an envelope and a vibrato run in software, written to the volume
// and pitch registers every 64 output frames.
#include "ChipCommon.hpp"

extern "C" {
#include "ayumi.h"
}
#include "Blip_Buffer.h"
#include "Gb_Apu.h"
#include "Kss_Scc_Apu.h"
#include "Nes_Apu.h"
#include "Sap_Apu.h"
#include "Sms_Apu.h"

#include <array>

/// @file ChipPsg.cpp
/// @brief The square-wave and wavetable chips: AY, SN76489, NES, Game Boy, POKEY, SCC.

namespace chip {
namespace {

const char* const offOn[] = {"OFF", "ON"};

/// @brief The knobs every chip of this kind has, before its own.
enum Common { cVol, cA, cD, cS, cR, cVibRate, cVibDepth, commonCount };
std::vector<ParamSpec> common(std::vector<ParamSpec> own)
{
    std::vector<ParamSpec> s = {{"vol", "VOLUME", "VOICE", 0, 15, 13},   {"a", "ATTACK", "ENVELOPE", 0, 31, 0},
                                {"d", "DECAY", "ENVELOPE", 0, 31, 14},  {"s", "SUSTAIN", "ENVELOPE", 0, 15, 10},
                                {"r", "RELEASE", "ENVELOPE", 0, 31, 10}, {"vibrate", "VIB RATE", "VOICE", 0, 15, 6},
                                {"vibdepth", "VIB DEPTH", "VOICE", 0, 15, 0}};
    s.insert(s.end(), own.begin(), own.end());
    return s;
}

/// @brief Note bookkeeping, the software envelope and vibrato, run in steps of 64 frames;
///        the chip itself is the subclass's.
class Psg : public Chip {
public:
    Psg(const std::vector<ParamSpec>& specs, int maxVoices) : v(defaults(specs)), voice(static_cast<std::size_t>(maxVoices)) {}
    int voices() const override { return voiceCount(); }
    void setRate(double r) override
    {
        rate = r;
        configure();
    }
    void setParam(int index, int value) override
    {
        if (index < 0 || index >= static_cast<int>(v.size())) return;
        v[static_cast<std::size_t>(index)] = value;
        changed();
    }
    void noteOn(int i, int note, int velocity) override
    {
        if (i < 0 || i >= static_cast<int>(voice.size())) return;
        Voice& k = voice[static_cast<std::size_t>(i)];
        k.note = note;
        k.velocity = velocity;
        k.env.gate(true);
        k.gate = true;
        k.fresh = true;
    }
    void noteOff(int i) override
    {
        if (i < 0 || i >= static_cast<int>(voice.size())) return;
        voice[static_cast<std::size_t>(i)].env.gate(false);
        voice[static_cast<std::size_t>(i)].gate = false;
    }
    void render(float* left, float* right, unsigned int frames) override
    {
        if (rate <= 0.0) {
            std::fill(left, left + frames, 0.0f);
            std::fill(right, right + frames, 0.0f);
            return;
        }
        for (unsigned int done = 0; done < frames;) {
            const unsigned int n = std::min(64u, frames - done);
            const double dt = n / rate;
            const double bend = vibrato.run(dt, v[cVibRate], v[cVibDepth]);
            for (int i = 0; i < voiceCount(); ++i) {
                Voice& k = voice[static_cast<std::size_t>(i)];
                const double env = k.env.run(dt, v[cA], v[cD], v[cS], v[cR]);
                const double level = env * v[cVol] / 15.0 * (0.35 + 0.65 * k.velocity / 127.0);
                update(i, noteHz(k.note + bend), level, k.fresh, k.gate);
                k.fresh = false;
            }
            synth(left + done, right + done, n);
            done += n;
        }
    }

protected:
    struct Voice {
        int note = 60, velocity = 100;
        bool gate = false, fresh = false;
        SoftEnvelope env;
    };
    virtual int voiceCount() const = 0;
    virtual void configure() = 0;     ///< the output rate is known (or changed)
    virtual void changed() {}         ///< a knob moved
    /// @brief Voice @p i now: its pitch, its level 0..1, whether its note just started, its gate.
    virtual void update(int i, double hz, double level, bool fresh, bool gate) = 0;
    virtual void synth(float* left, float* right, unsigned int frames) = 0;
    int vol15(double level) const { return std::clamp(static_cast<int>(std::lround(level * 15.0)), 0, 15); }

    std::vector<int> v;
    std::vector<Voice> voice;
    double rate = 0.0;
    Vibrato vibrato;
};

/// @brief A Blip_Buffer at the output rate, clocked at a chip's clock, for the gme chips.
struct Blip {
    Blip_Buffer buffer;
    std::array<blip_sample_t, 64> samples{};
    void setup(double rate, long clock)
    {
        buffer.set_sample_rate(static_cast<long>(rate), 100);
        buffer.clock_rate(static_cast<uint32_t>(clock));
        buffer.bass_freq(16);
        buffer.clear();
    }
    template <typename Apu>
    void run(Apu& apu, float* left, float* right, unsigned int frames, float gain)
    {
        const blip_time_t t = buffer.count_clocks(static_cast<long>(frames));
        apu.end_frame(t);
        buffer.end_frame(t);
        const long got = buffer.read_samples(samples.data(), static_cast<long>(frames));
        for (unsigned int i = 0; i < frames; ++i) {
            const float s = static_cast<long>(i) < got ? samples[i] * gain : 0.0f;
            left[i] = right[i] = s;
        }
    }
};

// --- AY-3-8910 / YM2149 --------------------------------------------------------------------

const char* const ayMix[] = {"TONE", "NOISE", "TONE+NOISE"};
const char* const ayEnv[] = {"OFF", "\\\\\\\\ SAW", "\\___", "\\/\\/ TRI", "\\---", "//// SAW", "/---", "/\\/\\ TRI", "/___"};
const char* const ayEnvOct[] = {"-2", "-1", "0", "+1", "+2"};
const char* const ayChip[] = {"AY-3-8910", "YM2149"};
const char* const ayStereo[] = {"MONO", "ABC"};
enum AyP { ayMixP = commonCount, ayNoise, ayEnvP, ayEnvOctP, ayChipP, ayStereoP };

const std::vector<ParamSpec>& aySpecs()
{
    static const std::vector<ParamSpec> s = common({{"mix", "MIXER", "CHIP", 0, 2, 0, ayMix}, {"noise", "NOISE", "CHIP", 0, 31, 8},
                                                    {"env", "HW ENVELOPE", "CHIP", 0, 8, 0, ayEnv},
                                                    {"envoct", "ENV OCTAVE", "CHIP", 0, 4, 2, ayEnvOct},
                                                    {"chip", "CHIP", "CHIP", 0, 1, 0, ayChip}, {"stereo", "STEREO", "CHIP", 0, 1, 1, ayStereo}});
    return s;
}

class Ay : public Psg {
public:
    Ay() : Psg(aySpecs(), 3) {}

protected:
    static constexpr double clock = 1000000.0;   // the CPC's
    int voiceCount() const override { return 3; }
    void configure() override
    {
        ayumi_configure(&ay, v[ayChipP], clock, static_cast<int>(rate));
        changed();
    }
    void changed() override
    {
        if (rate <= 0.0) return;
        static constexpr double pans[3] = {0.1, 0.5, 0.9};
        for (int i = 0; i < 3; ++i) ayumi_set_pan(&ay, i, v[ayStereoP] ? pans[i] : 0.5, 0);
        ayumi_set_noise(&ay, v[ayNoise]);
    }
    void update(int i, double hz, double level, bool fresh, bool) override
    {
        const int period = std::clamp(static_cast<int>(std::lround(clock / (16.0 * hz))), 1, 4095);
        ayumi_set_tone(&ay, i, period);
        const bool envelope = v[ayEnvP] > 0 && level > 0.0;
        ayumi_set_mixer(&ay, i, v[ayMixP] == 1, v[ayMixP] == 0, envelope);
        ayumi_set_volume(&ay, i, vol15(level));
        if (envelope) {   // the one envelope, in step with the latest note (the buzzer sound)
            const double e = period / 16.0 / std::pow(2.0, v[ayEnvOctP] - 2);
            ayumi_set_envelope(&ay, std::clamp(static_cast<int>(std::lround(e)), 1, 65535));
            if (fresh) ayumi_set_envelope_shape(&ay, 7 + v[ayEnvP]);
        }
    }
    void synth(float* left, float* right, unsigned int frames) override
    {
        for (unsigned int i = 0; i < frames; ++i) {
            ayumi_process(&ay);
            ayumi_remove_dc(&ay);
            left[i] = static_cast<float>(ay.left);
            right[i] = static_cast<float>(ay.right);
        }
    }
    ayumi ay{};
};

// --- SN76489 ---------------------------------------------------------------------------------

const char* const snMode[] = {"TONE", "WHITE NOISE", "PERIODIC"};
enum SnP { snModeP = commonCount };
const std::vector<ParamSpec>& snSpecs()
{
    static const std::vector<ParamSpec> s = common({{"mode", "MODE", "CHIP", 0, 2, 0, snMode}});
    return s;
}

class Sn : public Psg {
public:
    Sn() : Psg(snSpecs(), 3) {}

protected:
    static constexpr long clock = 3579545;
    int voiceCount() const override { return v[snModeP] == 0 ? 3 : 1; }
    void configure() override
    {
        blip.setup(rate, clock);
        apu.output(&blip.buffer);
        apu.reset();
        apu.volume(1.0);
    }
    void tone(int c, int period, int att)
    {
        apu.write_data(0, 0x80 | (c << 5) | (period & 0x0f));
        apu.write_data(0, (period >> 4) & 0x3f);
        apu.write_data(0, 0x90 | (c << 5) | att);
    }
    void update(int i, double hz, double level, bool, bool) override
    {
        const int att = 15 - vol15(level);
        if (v[snModeP] == 0) {
            tone(i, std::clamp(static_cast<int>(clock / (32.0 * hz)), 1, 1023), att);
            apu.write_data(0, 0xf0 | 15);
            return;
        }
        // noise clocked by channel 3's tone: the periodic kind sounds 4 octaves under it
        const double divisor = v[snModeP] == 2 ? 512.0 : 32.0;
        tone(2, std::clamp(static_cast<int>(clock / (divisor * hz)), 1, 1023), 15);
        apu.write_data(0, 0xe0 | (v[snModeP] == 1 ? 0x04 : 0x00) | 3);
        apu.write_data(0, 0xf0 | att);
        for (int c = 0; c < 2; ++c) apu.write_data(0, 0x90 | (c << 5) | 15);
    }
    void synth(float* left, float* right, unsigned int frames) override { blip.run(apu, left, right, frames, 1.0f / 16384.0f); }
    Blip blip;
    Sms_Apu apu;
};

// --- NES 2A03 --------------------------------------------------------------------------------

const char* const nesMode[] = {"2 PULSE", "PULSE+TRI", "TRIANGLE", "NOISE"};
const char* const nesDuty[] = {"12.5%", "25%", "50%", "75%"};
const char* const nesNoise[] = {"LONG", "SHORT"};
enum NesP { nesModeP = commonCount, nesDutyP, nesNoiseP };
const std::vector<ParamSpec>& nesSpecs()
{
    static const std::vector<ParamSpec> s = common({{"mode", "MODE", "CHIP", 0, 3, 1, nesMode}, {"duty", "DUTY", "CHIP", 0, 3, 2, nesDuty},
                                                    {"noise", "NOISE", "CHIP", 0, 1, 0, nesNoise}});
    return s;
}

class Nes : public Psg {
public:
    Nes() : Psg(nesSpecs(), 3) {}

protected:
    static constexpr long clock = 1789773;
    int voiceCount() const override
    {
        static constexpr int counts[4] = {2, 3, 1, 1};
        return counts[v[nesModeP] & 3];
    }
    void configure() override
    {
        blip.setup(rate, clock);
        apu.output(&blip.buffer);
        apu.reset(false);
        apu.write_register(0, 0x4015, 0x0f);
        apu.write_register(0, 0x4017, 0x40);
        apu.write_register(0, 0x4001, 0x08);
        apu.write_register(0, 0x4005, 0x08);
        lastHi.fill(-1);
    }
    void changed() override
    {   // a change of mode: whatever was playing is silenced
        apu.write_register(0, 0x4000, 0x30);
        apu.write_register(0, 0x4004, 0x30);
        apu.write_register(0, 0x4008, 0x80);
        apu.write_register(0, 0x400c, 0x30);
    }
    /// @brief The channel voice @p i plays in this mode: 0, 1 pulses, 2 triangle, 3 noise.
    int channel(int i) const
    {
        switch (v[nesModeP] & 3) {
        case 0: return i;
        case 1: return i;
        case 2: return 2;
        default: return 3;
        }
    }
    void update(int i, double hz, double level, bool fresh, bool) override
    {
        const int c = channel(i);
        if (c < 2) {
            const int base = 0x4000 + c * 4;
            const int t = std::clamp(static_cast<int>(clock / (16.0 * hz)) - 1, 8, 2047);
            apu.write_register(0, static_cast<nes_addr_t>(base), (v[nesDutyP] << 6) | 0x30 | vol15(level));
            apu.write_register(0, static_cast<nes_addr_t>(base + 2), t & 0xff);
            if (fresh || lastHi[static_cast<std::size_t>(c)] != (t >> 8)) {   // the high byte restarts the phase: only when it must
                apu.write_register(0, static_cast<nes_addr_t>(base + 3), 0xf8 | (t >> 8));
                lastHi[static_cast<std::size_t>(c)] = t >> 8;
            }
        } else if (c == 2) {   // no volume: on or off
            const int t = std::clamp(static_cast<int>(clock / (32.0 * hz)) - 1, 2, 2047);
            apu.write_register(0, 0x4008, level > 0.02 ? 0xff : 0x80);
            apu.write_register(0, 0x400a, t & 0xff);
            if (fresh || lastHi[2] != (t >> 8)) {
                apu.write_register(0, 0x400b, 0xf8 | (t >> 8));
                lastHi[2] = t >> 8;
            }
        } else {
            const double note = 69.0 + 12.0 * std::log2(hz / 440.0);
            const int idx = std::clamp(static_cast<int>((96.0 - note) / 4.0), 0, 15);
            apu.write_register(0, 0x400c, 0x30 | vol15(level));
            apu.write_register(0, 0x400e, (v[nesNoiseP] << 7) | idx);
            if (fresh) apu.write_register(0, 0x400f, 0xf8);
        }
    }
    void synth(float* left, float* right, unsigned int frames) override { blip.run(apu, left, right, frames, 1.0f / 16384.0f); }
    Blip blip;
    Nes_Apu apu;
    std::array<int, 3> lastHi{};
};

// --- wavetables, for the Game Boy and the SCC --------------------------------------------------

const char* const waveNames[] = {"SINE", "TRIANGLE", "SAW", "SQUARE", "PULSE 25%", "ORGAN", "BRASS", "HOLLOW"};
/// @brief Wave @p shape at step @p i of 32, -1..1.
double wavetable(int shape, int i)
{
    const double ph = (i + 0.5) / 32.0, tau = 6.283185307179586;
    switch (shape) {
    case 0: return std::sin(tau * ph);
    case 1: return ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph;
    case 2: return 2.0 * ph - 1.0;
    case 3: return ph < 0.5 ? 1.0 : -1.0;
    case 4: return ph < 0.25 ? 1.0 : -1.0;
    case 5: return (std::sin(tau * ph) + 0.5 * std::sin(2 * tau * ph) + 0.33 * std::sin(4 * tau * ph)) / 1.5;
    case 6: return std::tanh(2.5 * (2.0 * ph - 1.0 + 0.3 * std::sin(tau * ph)));
    default: return (std::sin(tau * ph) + 0.6 * std::sin(3 * tau * ph)) / 1.2;
    }
}

// --- Game Boy ----------------------------------------------------------------------------------

const char* const gbMode[] = {"2 PULSE", "PULSE+WAVE", "WAVE", "NOISE"};
const char* const gbDir[] = {"DOWN", "UP"};
const char* const gbLevel[] = {"100%", "50%", "25%"};
const char* const gbWidth[] = {"15 BIT", "7 BIT"};
enum GbP { gbModeP = commonCount, gbDutyP, gbEnvStep, gbEnvDir, gbWaveP, gbLevelP, gbWidthP };
const std::vector<ParamSpec>& gbSpecs()
{
    static const std::vector<ParamSpec> s = common({{"mode", "MODE", "CHIP", 0, 3, 1, gbMode}, {"duty", "DUTY", "CHIP", 0, 3, 2, nesDuty},
                                                    {"envstep", "HW ENV STEP", "CHIP", 0, 7, 0}, {"envdir", "HW ENV DIR", "CHIP", 0, 1, 0, gbDir},
                                                    {"wave", "WAVE", "CHIP", 0, 7, 1, waveNames}, {"level", "WAVE LEVEL", "CHIP", 0, 2, 0, gbLevel},
                                                    {"width", "NOISE", "CHIP", 0, 1, 0, gbWidth}});
    return s;
}

/// The Game Boy's volume moves only by its own envelope, set when a note is triggered: so the
/// software envelope's level is taken at the trigger, and at note-off (and when it has
/// decayed away) the channel is triggered again from where it is with the hardware envelope
/// falling - which clicks a little, as the real thing does.
class Gb : public Psg {
public:
    Gb() : Psg(gbSpecs(), 3) {}

protected:
    static constexpr long clock = 4194304;
    int voiceCount() const override
    {
        static constexpr int counts[4] = {2, 3, 1, 1};
        return counts[v[gbModeP] & 3];
    }
    void configure() override
    {
        blip.setup(rate, clock);
        apu.output(&blip.buffer);
        apu.reset();
        apu.write_register(0, 0xff26, 0x80);
        apu.write_register(0, 0xff24, 0x77);
        apu.write_register(0, 0xff25, 0xff);
        changed();
    }
    void changed() override
    {
        if (rate <= 0.0) return;
        apu.write_register(0, 0xff1a, 0x00);   // the wave written with its channel off
        for (int i = 0; i < 16; ++i) {
            const int a = std::clamp(static_cast<int>(std::lround((wavetable(v[gbWaveP], i * 2) + 1.0) * 7.5)), 0, 15);
            const int b = std::clamp(static_cast<int>(std::lround((wavetable(v[gbWaveP], i * 2 + 1) + 1.0) * 7.5)), 0, 15);
            apu.write_register(0, static_cast<unsigned>(0xff30 + i), (a << 4) | b);
        }
        apu.write_register(0, 0xff1a, 0x80);
        lastGate.fill(false);
    }
    int channel(int i) const
    {
        switch (v[gbModeP] & 3) {
        case 0: return i;
        case 1: return i;
        case 2: return 2;
        default: return 3;
        }
    }
    void update(int i, double hz, double level, bool fresh, bool gate) override
    {
        const int c = channel(i);
        const bool released = lastGate[static_cast<std::size_t>(i)] && !gate;
        lastGate[static_cast<std::size_t>(i)] = gate;
        const int env = (vol15(level) << 4) | (v[gbEnvDir] << 3) | v[gbEnvStep];
        // released: from the level now, falling at the release's pace (a step of 1..7)
        const int fall = (vol15(level) << 4) | std::clamp(v[cR] / 4, 1, 7);
        if (c < 2) {
            const int base = c == 0 ? 0xff10 : 0xff15;
            const int x = std::clamp(2048 - static_cast<int>(131072.0 / hz), 0, 2047);
            apu.write_register(0, static_cast<unsigned>(base + 1), v[gbDutyP] << 6);
            apu.write_register(0, static_cast<unsigned>(base + 3), x & 0xff);
            if (fresh || released) {
                apu.write_register(0, static_cast<unsigned>(base + 2), fresh ? env : fall);
                apu.write_register(0, static_cast<unsigned>(base + 4), 0x80 | (x >> 8));
            } else {
                apu.write_register(0, static_cast<unsigned>(base + 4), x >> 8);
            }
        } else if (c == 2) {
            const int x = std::clamp(2048 - static_cast<int>(65536.0 / hz), 0, 2047);
            static constexpr int levels[3] = {0x20, 0x40, 0x60};
            apu.write_register(0, 0xff1c, level > 0.02 ? levels[v[gbLevelP] % 3] : 0x00);
            apu.write_register(0, 0xff1d, x & 0xff);
            apu.write_register(0, 0xff1e, (fresh ? 0x80 : 0) | (x >> 8));
        } else {
            const double note = 69.0 + 12.0 * std::log2(hz / 440.0);
            const int k = std::clamp(static_cast<int>(96.0 - note), 0, 95);
            apu.write_register(0, 0xff22, ((k / 8) << 4) | (v[gbWidthP] << 3) | (k % 8));
            if (fresh || released) {
                apu.write_register(0, 0xff21, fresh ? env : fall);
                apu.write_register(0, 0xff23, 0x80);
            }
        }
    }
    void synth(float* left, float* right, unsigned int frames) override { blip.run(apu, left, right, frames, 1.0f / 16384.0f); }
    Blip blip;
    Gb_Apu apu;
    std::array<bool, 3> lastGate{};
};

// --- POKEY ---------------------------------------------------------------------------------------

const char* const pokeyDist[] = {"5+17", "5", "5+4", "5'", "17 NOISE", "PURE", "4 BUZZ", "PURE'"};
const char* const pokeyRes[] = {"4 x 8 BIT", "2 x 16 BIT"};
enum PokeyP { pokeyDistP = commonCount, pokeyResP };
const std::vector<ParamSpec>& pokeySpecs()
{
    static const std::vector<ParamSpec> s = common({{"dist", "DISTORTION", "CHIP", 0, 7, 5, pokeyDist}, {"res", "RESOLUTION", "CHIP", 0, 1, 1, pokeyRes}});
    return s;
}

class Pokey : public Psg {
public:
    Pokey() : Psg(pokeySpecs(), 4) {}

protected:
    static constexpr long clock = 1789772;
    int voiceCount() const override { return v[pokeyResP] ? 2 : 4; }
    void configure() override
    {
        blip.setup(rate, clock);
        apu.reset(&impl);
        impl.volume(1.0);
        for (int i = 0; i < 4; ++i) apu.osc_output(i, &blip.buffer);
        changed();
    }
    void changed() override
    {
        if (rate <= 0.0) return;
        apu.write_data(0, 0xd208, v[pokeyResP] ? 0x78 : 0x00);   // joined pairs at 1.79 MHz, or 64 kHz
        for (int i = 0; i < 4; ++i) apu.write_data(0, static_cast<unsigned>(0xd201 + i * 2), 0);
    }
    void update(int i, double hz, double level, bool, bool) override
    {
        const int control = (v[pokeyDistP] << 5) | vol15(level);
        if (v[pokeyResP]) {
            const int n = std::clamp(static_cast<int>(std::lround(clock / (2.0 * hz))) - 7, 0, 65535);
            const unsigned lo = static_cast<unsigned>(0xd200 + i * 4);
            apu.write_data(0, lo, n & 0xff);
            apu.write_data(0, lo + 2, n >> 8);
            apu.write_data(0, lo + 1, 0);
            apu.write_data(0, lo + 3, control);
        } else {
            const int n = std::clamp(static_cast<int>(std::lround(63921.0 / (2.0 * hz))) - 1, 0, 255);
            apu.write_data(0, static_cast<unsigned>(0xd200 + i * 2), n);
            apu.write_data(0, static_cast<unsigned>(0xd201 + i * 2), control);
        }
    }
    void synth(float* left, float* right, unsigned int frames) override { blip.run(apu, left, right, frames, 1.0f / 16384.0f); }
    Blip blip;
    Sap_Apu_Impl impl;
    Sap_Apu apu;
};

// --- Konami SCC ----------------------------------------------------------------------------------

enum SccP { sccWaveP = commonCount, sccWave2P };
const std::vector<ParamSpec>& sccSpecs()
{
    static const std::vector<ParamSpec> s = common({{"wave", "WAVE", "CHIP", 0, 7, 2, waveNames}, {"wave2", "WAVE 4-5", "CHIP", 0, 7, 0, waveNames}});
    return s;
}

class Scc : public Psg {
public:
    Scc() : Psg(sccSpecs(), 5) {}

protected:
    static constexpr long clock = 3579545;
    int voiceCount() const override { return 5; }
    void configure() override
    {
        blip.setup(rate, clock);
        apu.output(&blip.buffer);
        apu.reset();
        apu.volume(1.0);
        apu.write(0, 0x8f, 0x1f);
        changed();
    }
    void changed() override
    {
        if (rate <= 0.0) return;
        for (int c = 0; c < 4; ++c)   // channels 4 and 5 share the fourth wave
            for (int i = 0; i < 32; ++i)
                apu.write(0, c * 32 + i,
                          static_cast<int8_t>(std::clamp(std::lround(wavetable(c == 3 ? v[sccWave2P] : v[sccWaveP], i) * 127.0), -128L, 127L)));
    }
    void update(int i, double hz, double level, bool, bool) override
    {
        const int period = std::clamp(static_cast<int>(clock / (32.0 * hz)) - 1, 8, 4095);
        apu.write(0, 0x80 + i * 2, period & 0xff);
        apu.write(0, 0x81 + i * 2, period >> 8);
        apu.write(0, 0x8a + i, vol15(level));
    }
    void synth(float* left, float* right, unsigned int frames) override { blip.run(apu, left, right, frames, 1.0f / 8192.0f); }
    Blip blip;
    Scc_Apu apu;
};

}  // namespace

const std::vector<ParamSpec>& psgParams(Type type)
{
    static const std::vector<ParamSpec> none;
    switch (type) {
    case Type::ay: return aySpecs();
    case Type::sn76489: return snSpecs();
    case Type::nes: return nesSpecs();
    case Type::gameboy: return gbSpecs();
    case Type::pokey: return pokeySpecs();
    case Type::scc: return sccSpecs();
    default: return none;
    }
}

const std::vector<Preset>& psgPresets(Type type)
{
    static const std::vector<Preset> ay = {{"PLAIN", {}},
                                           {"BUZZ BASS", {{"env", 5}, {"envoct", 2}, {"r", 4}}},
                                           {"TRI BASS", {{"env", 7}, {"envoct", 1}}},
                                           {"NOISE DRUM", {{"mix", 1}, {"d", 9}, {"s", 0}, {"r", 6}, {"noise", 4}}},
                                           {"ARP LEAD", {{"a", 0}, {"d", 16}, {"s", 8}, {"vibdepth", 3}}}};
    static const std::vector<Preset> sn = {{"PLAIN", {}},
                                           {"PLUCK", {{"d", 12}, {"s", 0}, {"r", 8}}},
                                           {"SNARE", {{"mode", 1}, {"d", 10}, {"s", 0}, {"r", 6}}},
                                           {"BUZZ BASS", {{"mode", 2}}}};
    static const std::vector<Preset> nes = {{"PULSE+TRI", {}},
                                            {"THIN LEAD", {{"mode", 0}, {"duty", 0}, {"vibdepth", 4}}},
                                            {"TRI BASS", {{"mode", 2}}},
                                            {"NOISE HAT", {{"mode", 3}, {"d", 8}, {"s", 0}, {"r", 5}, {"noise", 1}}}};
    static const std::vector<Preset> gb = {{"PULSE+WAVE", {}},
                                           {"PLUCK", {{"mode", 0}, {"envstep", 2}, {"duty", 1}}},
                                           {"WAVE BASS", {{"mode", 2}, {"wave", 5}}},
                                           {"NOISE", {{"mode", 3}, {"envstep", 1}, {"width", 1}}}};
    static const std::vector<Preset> pokey = {{"PURE 16 BIT", {}},
                                              {"BUZZ", {{"dist", 6}}},
                                              {"GRIT 8 BIT", {{"res", 0}, {"dist", 2}}},
                                              {"NOISE", {{"dist", 4}, {"d", 9}, {"s", 0}}}};
    static const std::vector<Preset> scc = {{"SAW", {}},
                                            {"ORGAN", {{"wave", 5}, {"a", 2}, {"s", 15}}},
                                            {"BRASS", {{"wave", 6}, {"a", 6}, {"vibdepth", 3}}},
                                            {"BELL", {{"wave", 7}, {"d", 18}, {"s", 0}, {"r", 16}}}};
    static const std::vector<Preset> none;
    switch (type) {
    case Type::ay: return ay;
    case Type::sn76489: return sn;
    case Type::nes: return nes;
    case Type::gameboy: return gb;
    case Type::pokey: return pokey;
    case Type::scc: return scc;
    default: return none;
    }
}

std::unique_ptr<Chip> makePsg(Type type)
{
    switch (type) {
    case Type::ay: return std::make_unique<Ay>();
    case Type::sn76489: return std::make_unique<Sn>();
    case Type::nes: return std::make_unique<Nes>();
    case Type::gameboy: return std::make_unique<Gb>();
    case Type::pokey: return std::make_unique<Pokey>();
    case Type::scc: return std::make_unique<Scc>();
    default: return nullptr;
    }
}

}  // namespace chip
