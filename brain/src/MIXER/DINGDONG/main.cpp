/// @file main.cpp
/// @brief dingdong: the DING DONG, a ring modulator of two transformers and four germanium diodes (Ring.hpp, a circuit
///        simulation), as an insert.
///
/// On the board the carrier comes in at a jack. Here it is an oscillator, at FREQ or at the note played on the insert's MIDI
/// line (INTERVAL beside it), or another track, the slot's sidechain. SPREAD sets the two sides' oscillators apart; MIX and
/// OUTPUT are not on the board either.

#include "Ring.hpp"

#include "cell/Halfband.hpp"
#include "runtime/Cell.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

namespace {

enum Value : int { vSignal, vCarrier, vGain, vNull, vSource, vFreq, vInterval, vWave, vSpread, vGlide, vDiodes, vMatch, vMix, vOutput, valueCount };
enum Meter : int { mIn, mOut, mD13, mD24, mCore, mHz, meterCount };
enum Source { oscillator, note, sidechain };

double hertz(double knob) { return 20.0 * std::pow(400.0, knob); }   // 20 Hz .. 8 kHz
double gainOf(double dB) { return std::pow(10.0, dB / 20.0); }

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "dingdong");
    d.instances = 1;
    cell::setCategory(d, "modulation");
    cell::setAudio(d, 4, 2, 2, 1);   // the slot's pair, and the sidechain's
    cell::setMidi(d, cell::midiNote | cell::midiPitchBend | cell::midiKnobs, 0);
    cell::addParam(d, "signal", "SIGNAL", "RING", 0, 1, 0.8f);
    cell::addParam(d, "carrier", "CARRIER", "RING", 0, 1, 0.5f);
    cell::addParam(d, "gain", "GAIN", "RING", 0, 1, 0.5f);
    cell::addParam(d, "null", "NULL", "RING", 0, 1, 0.5f);
    cell::addOption(d, "source", "SOURCE", "CARRIER", {"OSC", "NOTE", "SIDECHAIN"}, 0, cell::radio);
    cell::addParam(d, "freq", "FREQ", "CARRIER", 0, 1, 0.6f);
    cell::addParam(d, "interval", "INTERVAL", "CARRIER", -24, 36, 0);
    cell::addOption(d, "wave", "WAVE", "CARRIER", {"SINE", "TRIANGLE", "SAW", "SQUARE"}, 0, cell::radio);
    cell::addParam(d, "spread", "SPREAD", "CARRIER", 0, 1, 0);
    cell::addParam(d, "glide", "GLIDE", "CARRIER", 0, 1, 0.1f);
    cell::addOption(d, "diodes", "DIODES", "RING", {"1N34A", "BAT46", "1N4148"}, 0, cell::radio);
    cell::addParam(d, "match", "MISMATCH", "RING", 0, 1, 0.1f);
    cell::addParam(d, "mix", "MIX", "OUT", 0, 1, 1);
    cell::addParam(d, "output", "OUTPUT", "OUT", -24, 24, 0);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "d13", cell::level);     // the carrier's current through each pair, mA
    cell::addMeter(d, "d24", cell::level);
    cell::addMeter(d, "core", cell::level);    // T1's or T2's flux, 1 where it saturates
    cell::addMeter(d, "hz", cell::latest);     // the oscillator's
}

class Unit final : public cell::Processor {
public:
    Unit()
    {
        const auto d = std::make_unique<cell::Descriptor>();
        describe(*d);
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = d->params[i].def;
        for (int k = 0; k < 3; ++k) ding::diodes(k);   // the tables, before there is sound
    }
    void prepare(float sampleRate) override
    {
        fs = sampleRate > 0.0f ? static_cast<double>(sampleRate) : 48000.0;
        ease = 1.0 - std::exp(-1.0 / (0.005 * fs));
        reset();
    }
    void reset() override
    {
        for (Side& s : side) {
            s = Side{};
            s.ring.prepare(2.0 * fs);
        }
        side[1].phase = 0.0;
        now = aim();
        pitch = target();
    }
    void setParams(const float* values, int count) override { std::copy_n(values, std::min<int>(count, valueCount), v.begin()); }

    void process(const cell::Io& io) override
    {
        for (unsigned e = 0; e < io.midiCount; ++e) hear(io.midi[e].bytes);
        const int source = pick(vSource), wave = pick(vWave);
        const ding::Diode& diode = ding::diodes(pick(vDiodes));
        const double to = target(), slide = v[vGlide] <= 0.0f ? 1.0 : 1.0 - std::exp(-1.0 / (fs * 0.001 * std::pow(1000.0, static_cast<double>(v[vGlide]))));
        const double apart = std::pow(2.0, static_cast<double>(v[vSpread] * v[vSpread]) * 0.5);   // a tritone at the top
        const Knobs aims = aim();
        for (Side& s : side) s.ring.match(static_cast<double>(v[vMatch]));
        for (unsigned i = 0; i < io.frames; ++i) {
            pitch += (to - pitch) * slide;
            for (std::size_t k = 0; k < now.size(); ++k) now[k] += (aims[k] - now[k]) * ease;
            const double hz = std::min(440.0 * std::pow(2.0, pitch), 0.4 * fs);
            const double key = source == sidechain ? clean(io.in[2][i]) : 0.0;
            for (std::size_t c = 0; c < 2; ++c) {
                Side& s = side[c];
                const double x = clean(io.in[c][i]);
                peaks[mIn] = std::max(peaks[mIn], static_cast<float>(std::fabs(x)));
                // U1: 5 V at full scale, 100 k and 15 k ahead of the pots
                std::array<double, 2> in{}, by{};
                s.signalUp.run(x * (volts / 11.0) * now[kSignal], in[0], in[1]);
                if (source == sidechain) s.keyUp.run(key, by[0], by[1]);
                else for (double& b : by) b = turn(s, (c == 0 ? hz / apart : hz * apart) / (2.0 * fs), wave);
                s.ring.trim(now[kNull]);
                for (std::size_t k = 0; k < 2; ++k) in[k] = s.ring.run(diode, in[k], by[k] * volts * 0.4 * now[kCarrier]);
                // U2: 3.2 to 13.2 times, between its rails
                const double y = roof(s.down.run(in[0], in[1]) * (3.2 + 10.0 * now[kGain])) * loud;
                const double dry = s.dry;   // the filters take 1.9 samples
                s.dry = s.dry2, s.dry2 = x;
                const auto out = static_cast<float>((dry + (y - dry) * now[kMix]) * now[kOutput]);
                io.out[c][i] = out;
                peaks[mOut] = std::max(peaks[mOut], std::fabs(out));
                peaks[mCore] = std::max(peaks[mCore], static_cast<float>(std::max(std::fabs(s.ring.core1()), std::fabs(s.ring.core2()))));
                peaks[mD13] = std::max(peaks[mD13], static_cast<float>(s.ring.through(0) * 1000.0));
                peaks[mD24] = std::max(peaks[mD24], static_cast<float>(s.ring.through(1) * 1000.0));
            }
            peaks[mHz] = static_cast<float>(hz);
            look(io.out[0][i], static_cast<float>(side[0].shown), io.traces);
        }
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        std::copy(peaks.begin(), peaks.end(), m);
        for (std::size_t i = 0; i < mHz; ++i) peaks[i] = 0;
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        switch (index) {
        case vOutput: std::snprintf(out, size, "%+.1f dB", x); return;
        case vFreq: {
            const double f = hertz(x);
            if (f < 1000.0) std::snprintf(out, size, f < 100.0 ? "%.1f Hz" : "%.0f Hz", f);
            else std::snprintf(out, size, "%.2f kHz", f / 1000.0);
            return;
        }
        case vInterval: std::snprintf(out, size, "%+.0f", std::round(x)); return;
        case vNull: std::snprintf(out, size, "%+.0f", (x - 0.5) * 200.0); return;
        case vGlide:
            if (x <= 0) std::snprintf(out, size, "OFF");
            else std::snprintf(out, size, "%.0f ms", std::pow(1000.0, x));
            return;
        case vSource:
        case vWave:
        case vDiodes: return;
        default: std::snprintf(out, size, "%.0f%%", x * 100.0); return;
        }
    }

private:
    enum Knob { kSignal, kCarrier, kGain, kNull, kMix, kOutput, knobCount };   ///< those that glide
    using Knobs = std::array<double, knobCount>;
    struct Side {
        ding::Ring ring;
        cell::Doubler signalUp, keyUp;
        cell::Halver down;
        double phase = 0, shown = 0, dry = 0, dry2 = 0;
    };
    Knobs aim() const
    {
        const auto x = [this](int i) { return static_cast<double>(v[static_cast<std::size_t>(i)]); };
        return {x(vSignal), x(vCarrier), x(vGain), x(vNull), x(vMix), gainOf(x(vOutput))};
    }
    int pick(int i) const { return static_cast<int>(std::lround(v[static_cast<std::size_t>(i)])); }
    double target() const   // octaves from 440 Hz
    {
        if (pick(vSource) == note) return (static_cast<double>(key) - 69.0 + std::round(static_cast<double>(v[vInterval])) + bend * 2.0) / 12.0;
        return std::log2(hertz(static_cast<double>(v[vFreq])) / 440.0) + bend / 6.0;
    }
    void hear(const std::uint8_t* b)
    {
        if ((b[0] & 0xF0) == 0x90 && b[2] > 0) key = b[1];
        else if ((b[0] & 0xF0) == 0xE0) bend = (static_cast<double>(b[2] << 7 | b[1]) - 8192.0) / 8192.0;
    }
    static double turn(Side& s, double step, int wave)   // the next sample of the oscillator
    {
        s.phase += step;
        if (s.phase >= 1.0) s.phase -= std::floor(s.phase);
        const double p = s.phase;
        switch (wave) {
        case 0: s.shown = std::sin(6.283185307179586 * p); break;
        case 1: s.shown = p < 0.25 ? 4.0 * p : p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0; break;
        case 2: s.shown = 2.0 * p - 1.0 - blep(p, step); break;
        default: s.shown = (p < 0.5 ? 1.0 : -1.0) + blep(p, step) - blep(p < 0.5 ? p + 0.5 : p - 0.5, step); break;
        }
        return s.shown;
    }
    static double blep(double p, double d)   // rounds a jump of two at p = 0
    {
        if (p < d) return p /= d, p + p - p * p - 1.0;
        if (p > 1.0 - d) return p = (p - 1.0) / d, p * p + p + p + 1.0;
        return 0.0;
    }
    static double clean(float x) { return std::isfinite(x) ? static_cast<double>(std::clamp(x, -4.0f, 4.0f)) : 0.0; }
    static double roof(double v)   // an NE5532 on 12 V
    {
        const double a = std::fabs(v);
        if (a <= 9.0) return v;
        const double over = (a - 9.0) / 1.5;
        return std::copysign(9.0 + 1.5 * over / std::sqrt(1.0 + over * over), v);
    }
    /// What comes out and the carrier, for the panel: from where the carrier comes up through nothing.
    void look(float out, float carrier, cell::Trace* traces)
    {
        const bool starts = before < 0.0f && carrier >= 0.0f;
        before = carrier;
        if (drawn >= points) {
            if (++rested < 1400 || (!starts && rested < 4000)) return;
            drawn = rested = 0;
        }
        seen[0][static_cast<std::size_t>(drawn)] = out, seen[1][static_cast<std::size_t>(drawn)] = carrier;
        if (++drawn < points || !traces) return;
        for (std::size_t t = 0; t < 2; ++t) traces[t].write(seen[t].data(), points);
    }

    static constexpr double volts = 5.0;    ///< full scale at the jacks
    static constexpr double loud = 0.5;     ///< ... and 2 V at the output's: the ring takes much away
    static constexpr int points = 400;
    std::array<Side, 2> side;
    std::array<float, valueCount> v{};
    Knobs now{};
    double fs = 48000, ease = 0.004, pitch = 0, bend = 0;
    int key = 69;
    std::array<float, meterCount> peaks{};
    std::array<std::array<float, points>, 2> seen{};
    float before = 0;
    int drawn = 0, rested = 0;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
