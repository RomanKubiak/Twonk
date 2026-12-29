/// @file main.cpp
/// @brief valve: a synthesizer of vacuum tubes that could be built: two oscillators and a sub, ring modulator, filter
///        and VCA are tubes solved from their equations, in circuits with parts one can buy; which tube is in which
///        socket is picked while it plays, from files anyone can add to (tubes/README.txt).
///        See scripture/brain/cells/valve.md.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Asleep.hpp"
#include "runtime/Cell.hpp"
#include "Synth.hpp"

namespace {

using namespace valve;

class ValveCell final : public cell::Processor {
public:
    ValveCell()
    {
        cell::Descriptor d{};
        describe(d);
        for (int i = 0; i < valueCount; ++i) v[i] = d.params[i].def;
        for (std::size_t k = 0; k < soundOf.size(); ++k) {
            const cell::ParamInfo& p = d.params[soundOf[k]];
            const int i = soundOf[k];
            ways[k] = {p.min, p.max,
                       p.kind == cell::option || i >= vSocket || i == vOct1 || i == vOct2 || i == vSemi1 || i == vSemi2 ? Way::jump
                       : p.min > 0.0f && p.max >= 100.0f * p.min                                                      ? Way::ratio
                                                                                                                      : Way::line};
        }
        std::array<int, sockets> first;
        for (int s = 0; s < sockets; ++s) first[static_cast<std::size_t>(s)] = static_cast<int>(v[vSocket + s]);
        bencher = std::make_unique<Bencher>(first, true);
        bench.reset(bencher->take());
        synth.prepare(rate);
    }
    void prepare(float sampleRate) override
    {
        if (sampleRate > 0.0f) rate = sampleRate;
        synth.prepare(rate);
        reset();
    }
    void reset() override
    {
        synth.quiet();
        still = 0.0f, resting = false, sounding = -1;
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < valueCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
        if (const int now = static_cast<int>(std::lround(v[vChannel])); now != channel) {   // the ends of what is held would be another's
            if (channel >= 0) synth.allOff(v);
            channel = now;
        }
        if (count >= valueCount) morph();
        based = false;
        for (int s = 0; s < sockets; ++s) bencher->want(s, static_cast<int>(std::lround(v[vSocket + s])));
        bencher->match(v[vMatched] > 0.5f);
        const std::array<float, 3> now{v[vSupply], v[vCurrent], v[vPowerTo]};
        if (now != fed) fed = now, fresh = true;   // whether a plate has too much of it
    }
    void setBase(const float* values, int count) override
    {
        if (count < valueCount) return;
        std::copy_n(values, valueCount, base.begin());
        based = true;
    }
    void process(const cell::Io& io) override
    {
        const unsigned int n = std::min(io.frames, static_cast<unsigned int>(cell::maxFrames));
        hit();
        if (resting && !synth.held() && v[vOpen] <= 0.0f && !std::any_of(io.midi, io.midi + io.midiCount, [&](const cell::MidiEvent& e) { return cell::Asleep::plays(e) && mine(e); })) {
            solder(true);
            for (unsigned int i = 0; i < io.midiCount; ++i)
                if (mine(io.midi[i])) forward(io.midi[i]);   // the wheels and the pedal: they cost nothing
            for (std::size_t c = 0; c < 2; ++c) std::fill_n(io.out[c], n, 0.0f);
            synth.power.heat(static_cast<double>(v[vHeater]), static_cast<double>(n) / static_cast<double>(rate));
            return;
        }
        resting = false;
        solder(false);   // before the block: what fades in has to be the new ones' sound
        const cell::Transport& t = io.transport;
        synth.beat = t.beat, synth.beatsPerFrame = t.beatsPerFrame;
        synth.bar = t.beatsPerBar > 0 && t.beatUnit > 0 ? 4.0 * t.beatsPerBar / t.beatUnit : 4.0;
        unsigned int at = 0;
        for (unsigned int e = 0; e <= io.midiCount; ++e) {
            const unsigned int to = e < io.midiCount ? std::clamp(io.midi[e].frame, at, n) : n;
            if (to > at) synth.run(*bench, v, io.out[0] + at, static_cast<int>(to - at));
            at = to;
            if (e < io.midiCount && mine(io.midi[e])) forward(io.midi[e]);
        }
        if (fade != 0) {   // tubes being changed: down, the others in, up again
            const float step = 1.0f / (0.004f * rate);
            for (unsigned int i = 0; i < n; ++i) {
                gain = std::clamp(gain + (fade < 0 ? -step : step), 0.0f, 1.0f);
                io.out[0][i] *= gain;
            }
            if (fade > 0 && gain >= 1.0f) fade = 0;
        }
        for (unsigned int i = 0; i < n; ++i) m[mOut] = std::max(m[mOut], std::fabs(io.out[0][i]));
        std::copy_n(io.out[0], n, io.out[1]);
        still = synth.still() && v[vOpen] <= 0.0f ? still + static_cast<float>(n) / rate : 0.0f;
        if (still > 0.2f) resting = true;
    }
    /// @brief With no blocks the tubes are changed all the same, and their texts.
    bool idle() override
    {
        solder(true);
        return false;
    }
    bool changed() override
    {
        const bool was = fresh;
        fresh = false;
        return was;
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        m[mGate1] = synth.held() ? (synth.target[0] + 1.0f) / 128.0f : 0.0f;
        m[mGate2] = synth.held() ? (synth.target[1] + 1.0f) / 128.0f : 0.0f;
        m[mEnv1] = synth.seen[0], m[mEnv2] = synth.seen[1], m[mLfo1] = 0.5f + 0.5f * synth.seen[2], m[mLfo2] = 0.5f + 0.5f * synth.seen[3], m[mHeat] = synth.seen[4], m[mEnv3] = synth.seen[5];
        m[mBulbs] = static_cast<float>(bench->bulbs), m[mWatts] = static_cast<float>(bench->heaterWatts);
        const float volts = synth.lowest < 999.0f ? synth.lowest : v[vSupply];
        m[mVolts] = volts / static_cast<float>(Power::most), m[mGlow] = static_cast<float>(synth.power.kelvin[0]);
        synth.lowest = 1000.0f;
        m[mMorph] = v[vBankOn] > 0.5f ? v[vMorph] : 0.0f;
        std::copy(m.begin(), m.end(), to);
        m.fill(0.0f);
        synth.seen[0] = synth.seen[1] = synth.seen[4] = synth.seen[5] = 0.0f;
    }
    void paramText(int index, float value, char* to, std::size_t size) const override
    {
        if (index >= vBank) return paramText(soundOf[static_cast<std::size_t>(index - vBank)], value, to, size);
        const double x = static_cast<double>(value);
        const auto say = [&](const char* format, auto... a) { std::snprintf(to, size, format, a...); };
        if (index >= vMorphTubes) return cell::Processor::paramText(index, value, to, size);
        if (index >= vTube) {
            const Tube& t = (*bench->tubes)[static_cast<std::size_t>(index - vTube)];
            if (t.name.empty()) say("-");   // an empty text would be shown as a number
            else say("%c%s", t.letter(), t.name.c_str());
            return;
        }
        if (index >= vWarning) {
            const std::string w = warning(index - vWarning);
            return say("%s", w.empty() ? "-" : w.c_str());
        }
        if (index >= vParts) return say("%s", bench->parts[static_cast<std::size_t>(index - vParts)].c_str());
        if (index >= vSocket) {
            const Tube& t = (*bench->tubes)[static_cast<std::size_t>(std::clamp(static_cast<int>(std::lround(x)), 0, shelfSize - 1))];
            return say("%s", t.name.empty() ? "NONE" : t.name.c_str());
        }
        switch (index) {
        case vCutoff: return x < 1000.0 ? say("%.0f HZ", x) : say("%.2f KHZ", x / 1000.0);
        case vRate1:
        case vRate2:
            if (x < 0.1) return say("%.0f S", 1.0 / x);
            return x < 10.0 ? say("%.2f HZ", x) : x < 1000.0 ? say("%.0f HZ", x) : say("%.2f KHZ", x / 1000.0);
        case vA1: case vD1: case vR1: case vA2: case vD2: case vR2: case vA3: case vD3: case vR3:
        case vGlide: return x < 1.0 ? say("%.0f MS", x * 1000.0) : say("%.1f S", x);
        case vLevel: return say("%+.1f DB", x);
        case vOct1: case vOct2: case vSemi1: case vSemi2: return say(std::lround(x) ? "%+ld" : "%ld", std::lround(x));
        case vFine1: case vFine2: case vTune: return say("%+.0f CENT", x);
        case vWidth1: case vWidth2: return say("%.0f%%", x * 100.0);
        case vRate1Env3: case vRate2Env3: return x == 0.0 ? say("0") : say("%+.1f OCT", 8.0 * x * std::fabs(x));
        case vSupply: return say("%.0f V", x);
        case vHeater: return say("%.1f V", x * 6.3);
        case vSupplyEnv1: case vSupplyEnv2: case vSupplyEnv3: case vSupplyLfo1: case vSupplyLfo2: case vSupplyNoise: case vSupplyOsc1: return x == 0.0 ? say("0") : say("%+.0f V", 200.0 * x * std::fabs(x));
        case vBendRange: return say("%.0f", x);
        case vPitchLfo1: case vPitchLfo2: case vPitchEnv1: case vPitchEnv2: case vPitchEnv3: case vPitchNoise: {
            const double semis = 48.0 * x * x * x;
            return x == 0.0 ? say("0") : std::fabs(semis) < 1.0 ? say("%+.0f CENT", semis * 100.0) : say("%+.1f SEMI", semis);
        }
        case vFilterEnv: case vFilterLfo1: case vFilterLfo2: case vFilterEnv2: case vFilterEnv3: case vFilterNoise: case vFilterOsc1: case vFilterOsc2: {
            const double octaves = 7.0 * x * std::fabs(x);
            return x == 0.0 ? say("0") : say("%+.2f OCT", octaves);
        }
        case vVolLfo1: case vVolLfo2: case vVolEnv1: case vVolEnv2: case vVolEnv3: case vVolNoise: case vKeyTrack: return x == 0.0 ? say("0") : say("%+.0f%%", x * 100.0);
        case vChannel: return value < 0.5f ? say("ALL") : say("%.0f", x);
        case vNote: case vVelocity: return say("%.0f", x);
        default:
            if (index < lateFirst) return say("%.0f%%", x * 100.0);
            cell::Processor::paramText(index, value, to, size);
        }
    }
    // for the tests
    const Bench& on() const { return *bench; }
    bool rests() const { return resting; }
    Synth synth;

private:
    /// @brief How a value goes from A to B: in a line, by ratios (hertz, seconds), or at once half way (a choice, a tube, a semitone).
    struct Way {
        float min, max;
        enum Kind { line, ratio, jump } kind;
    };
    /// @brief The values between A (the panel's) and B, where MORPH stands. The core's modulation of a value of A's
    ///        moves the mixture by as much.
    void morph()
    {
        const float t = v[vBankOn] > 0.5f ? std::clamp(v[vMorph], 0.0f, 1.0f) : 0.0f;
        past = t > (past ? 0.48f : 0.52f);   // no chatter where it changes over
        if (t <= 0.0f) return;
        for (std::size_t k = 0; k < soundOf.size(); ++k) {
            const auto i = static_cast<std::size_t>(soundOf[k]);
            const Way& w = ways[k];
            const float b = std::clamp(v[vBank + k], w.min, w.max), a = based ? base[i] : v[i], moved = v[i] - a;
            if ((soundOf[k] >= vSocket || soundOf[k] == vMatched) && v[vMorphTubes] < 0.5f) continue;
            if (a == b) continue;
            const float mixed = w.kind == Way::jump ? (past ? b : a) : t >= 1.0f ? b : w.kind == Way::ratio ? a * std::pow(b / a, t) : a + (b - a) * t;
            v[i] = std::clamp(mixed + moved, w.min, w.max);
        }
    }
    /// @brief What is wrong with a socket's part, with the supply and the current as they are turned.
    std::string warning(int s) const
    {
        const auto i = static_cast<std::size_t>(s);
        const Bench::Load& l = bench->load[i];
        const int to = static_cast<int>(std::lround(v[vPowerTo]));
        const bool turned = to == 0 || to == (s == sFilter || s == sResonance ? 1 : s == sVca ? 2 : 3);
        if (l.volts > 0.0 && turned) {
            const double share = static_cast<double>(v[vSupply]) / Power::usual, volts = l.volts * share;
            const double watts = l.watts * share * (s == sShaper || s == sRing || s == sResonance || s == sVca ? static_cast<double>(v[vCurrent]) : 1.0);
            if (volts > l.mostVolts * 1.001) return "OVER ITS " + engineering(l.mostVolts, "V");
            if (watts > l.mostWatts * 1.05) return "OVER ITS " + engineering(l.mostWatts, "W");
            if (bench->warning[i].rfind("OVER ITS", 0) == 0) return "";
        }
        return bench->warning[i];
    }
    bool mine(const cell::MidiEvent& e) const
    {
        return channel <= 0 || e.addressed() || (e.bytes[0] & 0x0F) == channel - 1;
    }
    void forward(const cell::MidiEvent& e)
    {
        const int kind = e.bytes[0] & 0xF0, a = e.bytes[1] & 127, b = e.bytes[2] & 127;
        if (kind == 0x90 && b > 0) synth.noteOn(a, b, v);
        else if (kind == 0x80 || kind == 0x90) synth.noteOff(a, v);
        else if (kind == 0xE0) synth.bend = static_cast<float>((b << 7 | a) - 8192) / 8192.0f;
        else if (kind == 0xB0 && a == 1) synth.wheel = static_cast<float>(b) / 127.0f;
        else if (kind == 0xB0 && a == 64) synth.sustain(b >= 64, v);
        else if (kind == 0xB0 && a >= 120) synth.allOff(v);
    }
    void hit()   // the panel's own keys
    {
        const bool on = v[vHit] > 0.5f;
        const int note = std::clamp(static_cast<int>(std::lround(v[vNote])), 0, 127);
        if (on == (sounding >= 0)) return;
        if (on) synth.noteOn(sounding = note, std::clamp(static_cast<int>(std::lround(v[vVelocity])), 1, 127), v), resting = false;
        else synth.noteOff(sounding, v), sounding = -1;
    }
    /// @brief The next bench in, once the sound is down (or at once, where there is none).
    void solder(bool silent)
    {
        if (!next) next.reset(bencher->take());
        if (!next) return;
        if (!silent && gain > 0.0f) { fade = -1; return; }
        std::swap(bench, next);
        bencher->giveBack(next.release());
        synth.settle();
        fade = 1, fresh = true;
        if (silent) gain = 1.0f, fade = 0;
    }

    std::unique_ptr<Bencher> bencher;
    std::unique_ptr<Bench> bench, next;
    std::array<float, meterCount> m{};
    std::array<float, 3> fed{150.0f, 1.0f, 0.0f};
    float rate = 48000.0f, still = 0.0f, gain = 1.0f;
    int fade = 0, sounding = -1, channel = -1;
    bool resting = false, fresh = false, past = false, based = false;
    std::array<Way, soundOf.size()> ways{};
    std::array<float, valueCount> base{};
    float v[valueCount] = {};
};

static_assert(valueCount <= cell::maxParams, "a cell has no more values than that");

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<ValveCell>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
