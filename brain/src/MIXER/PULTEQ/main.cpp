/// @file main.cpp
/// @brief PULTEQ: the Pultec EQP-1A's equalizer as an insert, after consint's Pult-EQ (GPL-3.0, so this program is too:
///        README.md): boost and cut at the same low frequency, two bands of highs, on both sides alike or on middle and
///        side each with its own front, and a stage of tube.

#include "Engine.hpp"

#include "Cell.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <utility>

namespace {

using namespace pulteq;

enum Value : int { vMain = 0, vSide = settings, vEq = 2 * settings, vInput, vDrive, vSampling, vMix, vOutput, valueCount };
enum Meter : int { mIn, mOut, meterCount };

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "PULTEQ");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::setMidi(d, cell::midiKnobs, 0);
    cell::setCategory(d, "equalizer");
    for (const char* side : {"", "s."}) {   // the front; the side's own, for M/S
        const char* group = *side ? "SIDE" : "EQ";
        std::array<char, cell::nameSize> full{};
        const auto id = [&](const char* name) {
            std::snprintf(full.data(), full.size(), "%s%s", side, name);
            return full.data();
        };
        cell::addParam(d, id("boostlow"), "LOW BOOST", group, 0, 10, 0);
        cell::addParam(d, id("attenlow"), "LOW ATTEN", group, 0, 10, 0);
        cell::addParam(d, id("boosthigh"), "HIGH BOOST", group, 0, 10, 0);
        cell::addParam(d, id("attenhigh"), "HIGH ATTEN", group, 0, 10, 0);
        cell::addParam(d, id("bandwidth"), "BANDWIDTH", group, 0, 10, 0);
        cell::addOption(d, id("low"), "LOW FREQ", group, {"20", "30", "60", "100"}, 2);
        cell::addOption(d, id("high"), "HIGH FREQ", group, {"3K", "4K", "5K", "6K", "10K", "12K", "16K"}, 4);
        cell::addOption(d, id("cut"), "ATTEN SEL", group, {"20K", "10K", "5K"}, 0);
    }
    cell::addOption(d, "eq", "EQ", "UNIT", {"OUT", "STEREO", "MID/SIDE"}, 1);
    cell::addParam(d, "input", "INPUT", "UNIT", -24, 24, 0);
    cell::addParam(d, "drive", "DRIVE", "UNIT", 0, 10, 0);
    cell::addOption(d, "sampling", "SAMPLING", "UNIT", {"1X", "2X", "4X"}, 1);
    cell::addParam(d, "mix", "MIX", "UNIT", 0, 1, 1);
    cell::addParam(d, "output", "OUTPUT", "UNIT", -24, 24, 0);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

double gainOf(float dB) { return std::pow(10.0, static_cast<double>(dB) / 20.0); }

/// A stage at a multiple of the rate: made twice or four times as fast, bent, and back.
struct Stage {
    cell::Doubler up, up4;
    cell::Halver down, down4;
    template <class Shape>
    double run(double x, int sampling, Shape&& shape)
    {
        if (sampling == 0) return shape(x);
        double a = 0, b = 0;
        up.run(x, a, b);
        if (sampling == 1) return down.run(shape(a), shape(b));
        double a1 = 0, a2 = 0, b1 = 0, b2 = 0;
        up4.run(a, a1, a2), up4.run(b, b1, b2);
        const double first = down4.run(shape(a1), shape(a2));
        return down.run(first, down4.run(shape(b1), shape(b2)));
    }
};

class Unit final : public cell::Processor {
public:
    Unit()
    {
        const auto d = std::make_unique<cell::Descriptor>();
        describe(*d);
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = d->params[i].def;
        take();
        prepare(48000.0f);
    }
    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
        ease = 1.0 - std::exp(-1.0 / (0.004 * static_cast<double>(rate)));
        for (auto& c : channel) c.begin(rate);
        rest();
        drawn = 0;
    }
    void reset() override
    {
        for (auto& c : channel) c.clear();
        rest();
    }
    void setParams(const float* values, int count) override
    {
        const auto n = static_cast<std::size_t>(std::min<int>(count, valueCount));
        if (std::equal(values, values + n, v.begin())) return;
        std::copy_n(values, n, v.begin());
        take();
    }

    void process(const cell::Io& io) override
    {
        const unsigned n = io.frames;
        turn();
        for (unsigned i = 0; i < n; ++i) {
            const double g = in.next(ease);
            float l = 0.0f, r = 0.0f;
            for (std::size_t c = 0; c < 2; ++c) {
                const float x = std::isfinite(io.in[c][i]) ? std::clamp(io.in[c][i], -16.0f, 16.0f) : 0.0f;
                inLevel = std::max(inLevel, std::fabs(x));
                (c == 0 ? l : r) = static_cast<float>(static_cast<double>(x) * g);
                dry[c][i] = std::exchange(waitingDry[c], x), raw[c][i] = std::exchange(waiting[c], c == 0 ? l : r);   // the network takes a sample's time
            }
            wet[0][i] = split ? 0.5f * (l + r) : l, wet[1][i] = split ? 0.5f * (l - r) : r;
        }
        for (std::size_t c = 0; c < 2; ++c) channel[c].process(wet[c].data(), n);   // with the EQ out too: it is there again without a click
        for (unsigned i = 0; i < n; ++i) {
            const double there = circuit.next(ease), m = mix.next(ease), g = out.next(ease), stage = tube.next(ease);
            const double a = static_cast<double>(wet[0][i]) * flat, b = static_cast<double>(wet[1][i]) * flat;
            const std::array<double, 2> eq{split ? a + b : a, split ? a - b : b};
            for (std::size_t c = 0; c < 2; ++c) {
                double x = static_cast<double>(raw[c][i]), d = static_cast<double>(dry[c][i]);
                x += (eq[c] - x) * there;
                if (stage > 0.0) {   // the dry sound goes through the same filters, to stay in step
                    x += (hot[c].run(x, sampling, [&](double s) { return Tube::run(s, drive) * back; }) - x) * stage;
                    d += (cold[c].run(d, sampling, [](double s) { return s; }) - d) * stage;
                }
                const auto y = static_cast<float>((d + (x - d) * m) * g);
                io.out[c][i] = y;
                outLevel = std::max(outLevel, std::fabs(y));
            }
        }
        draw(4);
    }
    bool idle() override
    {
        draw(16);
        return drawn < 2 * points;
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mIn] = inLevel, m[mOut] = outLevel;
        inLevel = outLevel = 0.0f;
    }
    void paramText(int index, float value, char* text, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        if (index == vInput || index == vOutput) std::snprintf(text, size, "%+.1f dB", x);
        else if (index == vMix) std::snprintf(text, size, "%.0f %%", x * 100.0);
        else if (index == vDrive) value < 0.5f ? std::snprintf(text, size, "OFF") : std::snprintf(text, size, "%.0f", std::round(x));
        else if (index < vEq && index % settings < knobs) std::snprintf(text, size, "%.1f", x);
    }

private:
    static constexpr int points = 121;       ///< A curve's, 20 Hz to 20 kHz.
    static constexpr double flat = -1.0727;  ///< The network passes 0.6 dB less than it gets, and upside down.
    struct Glide {
        double now = 0.0, goal = 0.0;
        double next(double by)
        {
            now += (goal - now) * by;
            if (std::fabs(goal - now) < 1e-4) now = goal;
            return now;
        }
    };

    int whole(int i, int most) const { return std::clamp(static_cast<int>(std::lround(v[static_cast<std::size_t>(i)])), 0, most); }
    void take()
    {
        std::array<Front, 2> set{};
        for (std::size_t side = 0; side < 2; ++side)
            for (std::size_t k = 0; k < set[side].size(); ++k) {
                const float x = v[side * settings + k];
                set[side][k] = k < knobs ? x : std::round(x);
            }
        if (set != fronts) fronts = set, drawn = 0;
        in.goal = gainOf(std::clamp(v[vInput], -24.0f, 24.0f)), out.goal = gainOf(std::clamp(v[vOutput], -24.0f, 24.0f));
        mix.goal = static_cast<double>(std::clamp(v[vMix], 0.0f, 1.0f));
        turn();
    }
    /// What cannot glide - M/S or not, another DRIVE or SAMPLING - waits until its part has faded out, and brings it back.
    void turn()
    {
        const int eq = whole(vEq, 2);
        const bool apart = eq == 2;
        if (eq != 0 && apart != split && circuit.now <= 0.0) {
            split = apart;
            for (auto& c : channel) c.clear();
        }
        circuit.goal = eq != 0 && apart == split ? 1.0 : 0.0;
        channel[0].set(fronts[0]), channel[1].set(fronts[split ? 1 : 0]);
        const int d = whole(vDrive, 10), s = whole(vSampling, 2);
        if ((d != drive || s != sampling) && tube.now <= 0.0) {
            drive = d, sampling = s, back = Tube::gain(d);
            hot = cold = {};
        }
        tube.goal = drive > 0 && d == drive && s == sampling ? 1.0 : 0.0;
    }
    void rest()   // everything where it is to be, nothing on its way
    {
        hot = cold = {};
        circuit.now = tube.now = 0.0;
        waiting = waitingDry = {};
        turn();
        for (Glide* g : {&in, &out, &mix, &circuit, &tube}) g->now = g->goal;
        for (auto& c : channel) c.clear();
    }
    /// The two fronts' curves, some points at a time.
    void draw(int some)
    {
        if (!traces || drawn >= 2 * points) return;
        for (; some > 0 && drawn < 2 * points; --some, ++drawn) {
            const auto side = static_cast<std::size_t>(drawn / points);
            const int k = drawn % points;
            if (k == 0) curve.begin(fronts[side], rate);
            told[static_cast<std::size_t>(k)] = static_cast<float>(curve.dB(20.0 * std::pow(1000.0, static_cast<double>(k) / (points - 1))) + 0.61);
            if (k == points - 1) traces[side].write(told.data(), points);
        }
    }

    std::array<Channel, 2> channel;
    std::array<Front, 2> fronts{};
    std::array<float, valueCount> v{};
    std::array<std::array<float, cell::maxFrames>, 2> dry{}, wet{}, raw{};
    std::array<Stage, 2> hot, cold;
    std::array<float, 2> waiting{}, waitingDry{};
    Channel::Curve curve;
    std::array<float, points> told{};
    Glide in, out, mix, circuit, tube;
    double ease = 0.005, back = 1.0;
    float rate = 48000.0f, inLevel = 0, outLevel = 0;
    int drive = 0, sampling = 1, drawn = 0;
    bool split = false;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
