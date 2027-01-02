/// @file main.cpp
/// @brief tube2k2drive: the 2K2DRIVE, an overdrive on a 2K2M pentode (Drive2k2.hpp, a circuit simulation), as an insert.
///
/// The CV jack is the CV knob, 0 to 5 V (an LFO turns it like any value), and FOLLOW adds how loud the track is, or with KEY
/// at SIDECHAIN another one. MIX, OUTPUT and STEREO are not on the board. STEREO is two of the pedal on one CV; MONO is one,
/// fed both sides, and half the work.

#include "Drive2k2.hpp"

#include "runtime/Cell.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

namespace {

enum Value : int { vInput, vDrive, vCv, vFollow, vVactrol, vTreble, vLow, vGain, vScreen, vKey, vStereo, vMix, vOutput, valueCount };
enum Meter : int { mIn, mOut, mLight, mHeat, mGrid, meterCount };

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "tube2k2drive");
    d.instances = 1;
    cell::setCategory(d, "distortion");
    cell::setAudio(d, 4, 2, 2, 1);   // the slot's pair, and the sidechain's
    cell::setMidi(d, cell::midiKnobs, 0);
    cell::addParam(d, "input", "INPUT", "PREAMP", -24, 24, 0);
    cell::addParam(d, "drive", "DRIVE", "PREAMP", 0, 1, 0.5f);
    cell::addParam(d, "cv", "CV", "VACTROL", 0, 5, 0);
    cell::addParam(d, "follow", "FOLLOW", "VACTROL", 0, 1, 0);
    cell::addOption(d, "vactrol", "VACTROL", "VACTROL", {"RED", "GREEN", "BLUE"}, 1, cell::radio);
    cell::addParam(d, "treble", "TREBLE", "TONE", 0, 1, 0.5f);
    cell::addParam(d, "low", "LOW", "TONE", 0, 1, 0.5f);
    cell::addParam(d, "gain", "GAIN", "TONE", 0, 1, 0.5f);
    cell::addParam(d, "screen", "SCREEN", "TUBE", 0, 1, 0.5f);
    cell::addOption(d, "key", "KEY", "VACTROL", {"TRACK", "SIDECHAIN"}, 0, cell::toggle);
    cell::addOption(d, "stereo", "STEREO", "OUT", {"MONO", "STEREO"}, 1, cell::toggle);
    cell::addParam(d, "mix", "MIX", "OUT", 0, 1, 1);
    cell::addParam(d, "output", "OUTPUT", "OUT", -24, 24, 0);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "light", cell::level);    // the LED's, 1 at 5 V
    cell::addMeter(d, "heat", cell::level);     // the plate's current, mA
    cell::addMeter(d, "grid", cell::latest);    // the grid's most in the block, volts from the filament
}

double gainOf(double dB) { return std::pow(10.0, dB / 20.0); }

class Unit final : public cell::Processor {
public:
    Unit()
    {
        const auto d = std::make_unique<cell::Descriptor>();
        describe(*d);
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = d->params[i].def;
    }
    void prepare(float sampleRate) override
    {
        fs = sampleRate > 0.0f ? static_cast<double>(sampleRate) : 48000.0;
        reset();
    }
    void reset() override
    {
        now = aim();
        for (k2d::Channel& c : channel) c.turn(now.s), c.prepare(fs), c.turn(now.s);
        light.prepare(fs);
        loud = 0;
        for (auto& d : dry) d = {};
        at = 0;
    }
    void setParams(const float* values, int count) override { std::copy_n(values, std::min<int>(count, valueCount), v.begin()); }

    void process(const cell::Io& io) override
    {
        const bool two = v[vStereo] >= 0.5f, other = v[vKey] >= 0.5f;
        const int colour = static_cast<int>(std::lround(v[vVactrol]));
        const double decay = std::exp(-1.0 / (0.040 * fs)), rise = 1.0 - std::exp(-1.0 / (0.001 * fs));
        float most = -100.0f;
        for (unsigned from = 0; from < io.frames; from += piece) {
            const unsigned upto = std::min(io.frames, from + piece);
            glide();
            for (k2d::Channel& c : channel) c.turn(now.s);
            for (unsigned i = from; i < upto; ++i) {
                const double l = clean(io.in[0][i]), r = clean(io.in[1][i]);
                peaks[mIn] = std::max(peaks[mIn], static_cast<float>(std::max(std::fabs(l), std::fabs(r))));
                const double heard = std::fabs(other ? clean(io.in[2][i]) : 0.5 * (l + r));
                loud = heard > loud ? loud + (heard - loud) * rise : loud * decay;
                const double opened = light.next(colour, now.s.cv + now.s.follow * 7.0 * loud);
                const double leg = 1.0 / (1.0 / (1.0e5 * k2d::logTaper(1.0 - now.s.drive) + 20.0) + opened);
                const double in = now.in * volts;
                double a = 0, b = 0;
                if (two) a = channel[0].run(l * in, leg), b = channel[1].run(r * in, leg);
                else a = b = channel[0].run(0.5 * (l + r) * in, leg);
                // the dry sound waits for the filters round the oversampling, between three samples and four
                const std::size_t older = (at + 1) % late;
                const double dl = 0.54 * dry[0][at] + 0.46 * dry[0][older], dr = 0.54 * dry[1][at] + 0.46 * dry[1][older];
                dry[0][at] = l, dry[1][at] = r, at = older;
                io.out[0][i] = static_cast<float>((dl + (a * full - dl) * now.s.mix) * now.out);
                io.out[1][i] = static_cast<float>((dr + (b * full - dr) * now.s.mix) * now.out);
                peaks[mOut] = std::max(peaks[mOut], std::max(std::fabs(io.out[0][i]), std::fabs(io.out[1][i])));
                most = std::max(most, static_cast<float>(channel[0].grid()));
                peaks[mHeat] = std::max(peaks[mHeat], static_cast<float>(channel[0].current() * 1000.0));
                look(static_cast<float>(channel[0].plate()), static_cast<float>(channel[0].grid()), io.traces);
            }
            peaks[mLight] = std::max(peaks[mLight], static_cast<float>(light.light()));
        }
        peaks[mGrid] = most;
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        std::copy(peaks.begin(), peaks.end(), m);
        for (std::size_t i = 0; i < mGrid; ++i) peaks[i] = 0;
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        switch (index) {
        case vInput:
        case vOutput: std::snprintf(out, size, "%+.1f dB", x); return;
        case vCv: std::snprintf(out, size, "%.2f V", x); return;
        case vScreen: std::snprintf(out, size, "%.0fK", x < 0.5 ? 100.0 + 240.0 * x : 220.0 + 500.0 * (x - 0.5)); return;
        case vVactrol:
        case vKey:
        case vStereo: return;
        default: std::snprintf(out, size, "%.0f%%", x * 100.0); return;
        }
    }

private:
    struct Panel : k2d::Settings { double mix = 1; };   ///< MIX
    struct Now { Panel s; double in = 1, out = 1; };
    Now aim() const
    {
        const auto x = [this](int i) { return static_cast<double>(v[static_cast<std::size_t>(i)]); };
        Now n;
        n.s.drive = x(vDrive), n.s.cv = x(vCv), n.s.follow = x(vFollow), n.s.treble = x(vTreble), n.s.low = x(vLow), n.s.gain = x(vGain);
        n.s.screen = x(vScreen), n.s.mix = x(vMix), n.in = gainOf(x(vInput)), n.out = gainOf(x(vOutput));
        return n;
    }
    void glide()   // the knobs towards where they are set: 5 ms
    {
        const Now to = aim();
        const double k = 1.0 - std::exp(-static_cast<double>(piece) / (0.005 * fs));
        const auto move = [k](double& a, double b) { a = std::fabs(b - a) < 1e-5 ? b : a + (b - a) * k; };
        move(now.s.drive, to.s.drive), move(now.s.cv, to.s.cv), move(now.s.follow, to.s.follow), move(now.s.treble, to.s.treble);
        move(now.s.low, to.s.low), move(now.s.gain, to.s.gain), move(now.s.screen, to.s.screen), move(now.s.mix, to.s.mix);
        move(now.in, to.in), move(now.out, to.out);
    }
    static double clean(float x) { return std::isfinite(x) ? static_cast<double>(std::clamp(x, -16.0f, 16.0f)) : 0.0; }
    /// The plate and the grid for the panel, from where the plate passes its middle on the way up.
    void look(float plate, float grid, cell::Trace* traces)
    {
        middle += (plate - middle) * 0.0005f;
        const bool starts = before < middle && plate >= middle;
        before = plate;
        if (drawn >= points) {
            if (++rested < 1200 || (!starts && rested < 4800)) return;
            drawn = rested = 0;
        }
        seen[0][static_cast<std::size_t>(drawn)] = plate, seen[1][static_cast<std::size_t>(drawn)] = grid;
        if (++drawn < points || !traces) return;
        for (std::size_t t = 0; t < 2; ++t) traces[t].write(seen[t].data(), points);
    }

    static constexpr unsigned piece = 32;
    static constexpr std::size_t late = 4;      ///< the doublers and halvers there and back: 3.54 samples
    static constexpr double volts = 0.25;       ///< full scale at the input jack
    static constexpr double full = -2.5;        ///< ... and 0.4 V at the output's; the tube turns the sound over, MIX wants it upright
    static constexpr int points = 400;
    std::array<k2d::Channel, 2> channel;
    k2d::Vactrol light;
    std::array<float, valueCount> v{};
    Now now;
    double fs = 48000, loud = 0;
    std::array<std::array<double, late>, 2> dry{};
    std::size_t at = 0;
    std::array<float, meterCount> peaks{};
    std::array<std::array<float, points>, 2> seen{};
    float middle = 100, before = 100;
    int drawn = 0, rested = 0;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
