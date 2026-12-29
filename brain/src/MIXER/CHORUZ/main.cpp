/// @file main.cpp
/// @brief choruz: a chorus, ensemble and flanger that listens to the playing (Choruz.hpp), as a cell. After Choruz by
///        GreasyCratez (MIT).
///
/// SIDECHAIN EXTERNAL: its trackers listen to the slot's sidechain (inputs 2-3); silence while no track is named.
/// Trace 1 is the last seconds of the loudness, DYN and PITCH, trace 2 those of the three voices' delays.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "Choruz.hpp"

namespace {

enum MeterId { mIn, mOut, mPeak, mNote, mBright, mHertz, meterCount };

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "choruz");
    d.instances = 1;
    cell::setCategory(d, "modulation");
    cell::setAudio(d, 4, 2, 2, 1);   // the slot's pair, and the sidechain's
    cell::addOption(d, "algorithm", "ALGORITHM", "MOTION", {"CHORUS", "ENSEMBLE", "FLANGER"}, 0);
    cell::addOption(d, "shape", "SHAPE", "MOTION", {"SAW", "SINE", "RAMP"}, 1);
    cell::addParam(d, "rate", "RATE", "MOTION", 0, 1, 0.47f);
    cell::addOption(d, "sync", "SYNC", "MOTION", {"FREE", "SYNC"}, 0, cell::toggle);
    cell::addParam(d, "depth", "DEPTH", "MOTION", 0, 1, 0.7f);
    cell::addParam(d, "feedback", "FEEDBACK", "MOTION", 0, 1, 0.08f);
    cell::addParam(d, "width", "WIDTH", "MOTION", 0, 1, 0.25f);
    cell::addOption(d, "blend", "BLEND", "OUT", {"INTO", "WET", "MIX"}, 2);
    cell::addParam(d, "mix", "MIX", "OUT", 0, 1, 0.5f);
    cell::addParam(d, "output", "OUTPUT", "OUT", -24, 12, 0.0f);
    cell::addOption(d, "cvmode", "CABLES", "CABLES", {"SUM", "EXT", "ALT"}, 0);
    cell::addParam(d, "extrate", "EXT RATE", "CABLES", 0, 1, 0.31f);
    cell::addOption(d, "to_mix", "CABLE TO MIX", "CABLES", {"NONE", "DYN", "PITCH"}, 0);
    cell::addOption(d, "to_rate", "CABLE TO RATE", "CABLES", {"NONE", "DYN", "PITCH"}, 0);
    cell::addOption(d, "to_depth", "CABLE TO DEPTH", "CABLES", {"NONE", "DYN", "PITCH"}, 1);
    cell::addOption(d, "to_feedback", "CABLE TO FEEDBACK", "CABLES", {"NONE", "DYN", "PITCH"}, 0);
    cell::addParam(d, "by_mix", "MIX BY", "CABLES", -1, 1, 0.5f);
    cell::addParam(d, "by_rate", "RATE BY", "CABLES", -1, 1, 0.3f);
    cell::addParam(d, "by_depth", "DEPTH BY", "CABLES", -1, 1, -0.4f);
    cell::addParam(d, "by_feedback", "FEEDBACK BY", "CABLES", -1, 1, 0.5f);
    cell::addParam(d, "threshold", "THRESHOLD", "DYN", 0, 1, 0.5f);
    cell::addParam(d, "sense", "SENSE", "DYN", -40, 0, -10.0f);
    cell::addParam(d, "release", "RELEASE", "DYN", -1, 1, 0.0f);
    cell::addOption(d, "dynmode", "DYN IS", "DYN", {"FAST", "RISE", "GATE"}, 0);
    cell::addOption(d, "sidechain", "SIDECHAIN", "DYN", {"INTERNAL", "EXTERNAL"}, 0, cell::toggle);
    cell::addOption(d, "pitchmode", "PITCH IS", "PITCH", {"NOTE", "TONE", "V/OCT"}, 0);
    cell::addParam(d, "aim", "AIM", "PITCH", -1, 1, 0.0f);
    cell::addParam(d, "centre", "CENTRE", "PITCH", 28, 88, 52.0f);
    cell::addParam(d, "ramp", "RAMP", "PITCH", 0, 1, 0.0f);
    cell::addParam(d, "bright", "BRIGHT", "PITCH", 0, 1, 0.31f);
    cell::addParam(d, "wander", "WANDER", "BENT", 0, 1, 0.0f);
    cell::addParam(d, "rot", "BIT ROT", "BENT", 0, 1, 0.0f);
    cell::addParam(d, "starve", "STARVE", "BENT", 0, 1, 0.0f);
    cell::addParam(d, "hum", "HUM", "BENT", 0, 1, 0.0f);
    cell::addParam(d, "short", "SHORT", "BENT", 0, 1, 0.0f);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "peak", cell::level);     // the loudness the trackers hear
    cell::addMeter(d, "note", cell::latest);    // the note they hear, 0: none
    cell::addMeter(d, "highs", cell::latest);   // and how bright it is
    cell::addMeter(d, "hertz", cell::latest);   // the LFO now
}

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
        rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
        engine.prepare(rate);
    }
    void reset() override { engine.reset(); }
    void setParams(const float* values, int count) override { std::copy_n(values, std::min<int>(count, choruz::valueCount), v.begin()); }

    void process(const cell::Io& io) override
    {
        const float* const in[2] = {io.in[0], io.in[1]};
        const float* const key[2] = {io.in[2], io.in[3]};
        float* const out[2] = {io.out[0], io.out[1]};
        for (unsigned i = 0; i < io.frames; ++i) inLevel = std::max(inLevel, std::max(std::fabs(in[0][i]), std::fabs(in[1][i])));
        const choruz::Clock clock{io.transport.beat, io.transport.beatsPerFrame, (io.transport.flags & cell::transportRunning) != 0};
        engine.process(in, v[choruz::vSidechain] >= 0.5f ? key : nullptr, out, io.frames, v.data(), clock);
        for (unsigned i = 0; i < io.frames; ++i) outLevel = std::max(outLevel, std::max(std::fabs(out[0][i]), std::fabs(out[1][i])));
        peak = std::max(peak, engine.peak());

        // the picture: a column every fiftieth of a second
        since += io.frames;
        if (static_cast<float>(since) < rate / 50.0f) return;
        since = 0;
        heard[0][at] = engine.loud(), heard[1][at] = engine.dyn(), heard[2][at] = engine.pitch();
        for (std::size_t s = 0; s < 3; ++s) delays[s][at] = engine.delayMs(static_cast<int>(s));
        at = (at + 1) % columns;
        if (io.traces) tell(io.traces[0], heard), tell(io.traces[1], delays);
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mIn] = inLevel, m[mOut] = outLevel, m[mPeak] = peak, m[mNote] = engine.midi(), m[mBright] = engine.bright(), m[mHertz] = engine.hertz();
        inLevel = outLevel = peak = 0.0f;
    }
    int wordsWith(int i) const override { return i == choruz::vSync || i == choruz::vRate ? 0 : i + 1; }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        const auto say = [&](const char* format, auto... a) { std::snprintf(out, size, format, a...); };
        const auto time = [&](float s) { s < 1.0f ? say("%.0f ms", static_cast<double>(s) * 1000.0) : say("%.1f s", static_cast<double>(s)); };
        const auto hertz = [&](float h) { say(h < 10.0f ? "%.2f Hz" : "%.0f Hz", static_cast<double>(h)); };
        switch (index) {
        case choruz::vRate:
            if (v[choruz::vSync] >= 0.5f) say("%s", choruz::lengthOf(value).name);
            else if (choruz::rateHz(value) <= 0.0f) say("STILL");
            else hertz(choruz::rateHz(value));
            return;
        case choruz::vExtRate: hertz(choruz::extHz(value)); return;
        case choruz::vOutput: say("%+.1f dB", x); return;
        case choruz::vSense: say("%.0f dB", x); return;
        case choruz::vRelease:
            if (std::fabs(value) < 0.04f) say("FOLLOWS");
            else if (value < 0.0f) time(choruz::fallSeconds(value));
            else if (value > 0.98f) say("HOLDS");
            else time(choruz::holdSeconds(value));
            return;
        case choruz::vCentre: {
            static constexpr const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            const auto n = static_cast<int>(std::lround(value));
            say("%s%d", names[n % 12], n / 12 - 1);
            return;
        }
        case choruz::vRamp: value < 0.01f ? say("OFF") : time(choruz::rampSeconds(value)); return;
        case choruz::vByMix:
        case choruz::vByRate:
        case choruz::vByDepth:
        case choruz::vByFeedback:
        case choruz::vAim: say("%+.0f", x * 100.0); return;
        case choruz::vWidth: say("%.0f deg", x * 90.0); return;
        case choruz::vDepth:
        case choruz::vFeedback:
        case choruz::vMix:
        case choruz::vThreshold:
        case choruz::vBright: say("%.0f %%", x * 100.0); return;
        case choruz::vWander:
        case choruz::vRot:
        case choruz::vStarve:
        case choruz::vHum:
        case choruz::vShort: value < 0.005f ? say("OFF") : say("%.0f %%", x * 100.0); return;
        default: return;   // an option: its name is in out already
        }
    }

private:
    static constexpr std::size_t columns = 160;
    using Picture = std::array<std::array<float, columns>, 3>;
    void tell(cell::Trace& trace, const Picture& p) const   // the oldest column first
    {
        float told[3 * columns];
        for (std::size_t r = 0; r < 3; ++r)
            for (std::size_t k = 0; k < columns; ++k) told[r * columns + k] = p[r][(at + k) % columns];
        trace.write(told, 3 * columns);
    }

    choruz::Engine engine;
    std::array<float, choruz::valueCount> v{};
    float rate = 48000.0f, inLevel = 0, outLevel = 0, peak = 0;
    Picture heard{}, delays{};
    std::size_t at = 0;
    unsigned since = 0;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
