/// @file main.cpp
/// @brief delay: a digital delay of up to 40 s with four taps, each with its own time, level, side, filter and way
///        back (Delay.hpp), in time with the core's clock or free.
///
/// The taps' values come first and the rest after them, 58 in all: the core's modulation reaches the first 64 of a
/// cell, and a control change on the effect's MIDI line turns value i with controller 20 + i (cell::midiKnobs).
/// FREEZE is at 44, hence controller 64, a keyboard's pedal; RESO and CUTOFF at 51 and 54, hence 71 and 74, which is
/// what a MIDI track's steps send. test_delay holds them there.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <memory>
#include <string>

#include "runtime/Cell.hpp"
#include "Delay.hpp"

namespace {

enum MeterId { mIn, mOut, mTap, meterCount = mTap + dly::taps };

float placeOf(const char* length)   // where a synced time's knob stands for it
{
    for (std::size_t i = 0; i < dly::lengths.size(); ++i)
        if (std::string(dly::lengths[i].name) == length) return static_cast<float>(i) / static_cast<float>(dly::lengths.size() - 1);
    return 0.0f;
}

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "delay");
    d.instances = 1;
    cell::setCategory(d, "delay");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::setMidi(d, cell::midiKnobs, 0);
    struct Start { bool on; const char* time; float level, pan; };
    constexpr Start starts[dly::taps] = {{true, "1/8D", 0.8f, 0.0f}, {false, "1/4", 0.65f, -0.6f}, {false, "1/2", 0.6f, 0.6f}, {false, "1 BAR", 0.55f, 0.0f}};
    for (int t = 0; t < dly::taps; ++t) {
        const std::string id = "t" + std::to_string(t + 1) + "_", group = "TAP" + std::to_string(t + 1);
        const Start& s = starts[t];
        const auto add = [&](const char* name, const char* label, float min, float max, float def) { cell::addParam(d, (id + name).c_str(), label, group.c_str(), min, max, def); };
        cell::addOption(d, (id + "on").c_str(), "ON", group.c_str(), {}, s.on, cell::toggle);
        add("time", "TIME", 0, 1, placeOf(s.time));
        add("level", "LEVEL", 0, 1, s.level);
        add("pan", "PAN", -1, 1, s.pan);
        add("feed", "FEED", 0, 1, t == 0 ? 1.0f : 0.0f);
        cell::addOption(d, (id + "type").c_str(), "FILTER", group.c_str(), {"OFF", "LOW", "BAND", "HIGH", "NOTCH"}, 0, cell::combo);
        add("cutoff", "CUTOFF", 0, 1, 0.7f);
        add("reso", "RESO", 0, 1, 0.2f);
        add("mod", "MOD", -1, 1, 1.0f);
    }
    cell::addOption(d, "sync", "SYNC", "TIME", {"FREE", "SYNC"}, 1, cell::toggle);
    cell::addParam(d, "time", "TIME", "TIME", 0, 1, 0.5f);
    cell::addOption(d, "change", "CHANGE", "TIME", {"TAPE", "FADE"}, 0, cell::toggle);
    cell::addParam(d, "glide", "GLIDE", "TIME", 0, 1, 0.4f);
    cell::addParam(d, "send", "SEND", "LOOP", 0, 1, 1.0f);
    cell::addParam(d, "feedback", "FEEDBACK", "LOOP", 0, 1.2f, 0.45f);
    cell::addParam(d, "cross", "CROSS", "LOOP", 0, 1, 0.0f);
    cell::addParam(d, "low", "LOW CUT", "LOOP", 0, 1, 0.3f);
    cell::addOption(d, "freeze", "FREEZE", "LOOP", {}, 0, cell::toggle);
    cell::addParam(d, "high", "HIGH CUT", "LOOP", 0, 1, 0.85f);
    cell::addParam(d, "drive", "DRIVE", "LOOP", 0, 1, 0.0f);
    cell::addOption(d, "shape", "SHAPE", "LFO", {"SINE", "TRIANGLE", "RAMP UP", "RAMP DOWN", "SQUARE", "RANDOM", "S+H", "WOW"}, 0, cell::combo);
    cell::addOption(d, "lfosync", "LFO SYNC", "LFO", {"FREE", "SYNC"}, 0, cell::toggle);
    cell::addParam(d, "rate", "RATE", "LFO", 0, 1, 0.5f);
    cell::addParam(d, "depth", "DEPTH", "LFO", 0, 1, 0.0f);
    cell::addParam(d, "reso", "RESO", "FILTERS", -1, 1, 0.0f);
    cell::addParam(d, "lfofilter", "LFO>CUT", "LFO", -1, 1, 0.0f);
    cell::addParam(d, "phase", "PHASE", "LFO", 0, 1, 0.5f);
    cell::addParam(d, "cutoff", "CUTOFF", "FILTERS", -1, 1, 0.0f);
    cell::addParam(d, "spread", "SPREAD", "OUT", 0, 1, 0.0f);
    cell::addParam(d, "duck", "DUCK", "OUT", 0, 1, 0.0f);
    cell::addParam(d, "mix", "MIX", "OUT", 0, 1, 0.35f);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    for (int t = 0; t < dly::taps; ++t) cell::addMeter(d, ("tap" + std::to_string(t + 1)).c_str(), cell::level);
}

class Unit final : public cell::Processor {
public:
    Unit()
    {
        const auto d = std::make_unique<cell::Descriptor>();
        describe(*d);
        for (int i = 0; i < dly::paramCount; ++i) v[i] = d->params[i].def;
    }
    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
        engine.prepare(static_cast<double>(rate));
    }
    void reset() override { engine.reset(); }
    void setParams(const float* values, int count) override { std::copy_n(values, std::min<int>(count, dly::paramCount), v); }

    void process(const cell::Io& io) override
    {
        dly::Clock clock;
        clock.beat = io.transport.beat, clock.beatsPerFrame = io.transport.beatsPerFrame, clock.tempo = io.transport.tempo;
        clock.running = (io.transport.flags & cell::transportRunning) != 0;
        const float* const in[2] = {io.in[0], io.in[1]};
        float* const out[2] = {io.out[0], io.out[1]};
        for (unsigned i = 0; i < io.frames; ++i) inLevel = std::max(inLevel, std::max(std::fabs(in[0][i]), std::fabs(in[1][i])));
        engine.process(in, out, io.frames, v, clock);
        for (unsigned i = 0; i < io.frames; ++i) outLevel = std::max(outLevel, std::max(std::fabs(out[0][i]), std::fabs(out[1][i])));
        for (int t = 0; t < dly::taps; ++t) tapLevel[t] = std::max(tapLevel[t], engine.tapPeak(t));

        // for the picture, 30 times a second: how much it shows, where the taps are; then what the line holds
        since += io.frames;
        if (io.traces && static_cast<float>(since) >= rate / 30.0f) {
            since = 0;
            const double longest = engine.longestSeconds();
            if (longest > span * 0.95 || longest < span * 0.5) span = std::max(longest * 1.15, 0.02);
            float at[1 + dly::taps] = {static_cast<float>(span)};
            for (int t = 0; t < dly::taps; ++t) at[1 + t] = static_cast<float>(engine.tapSeconds(t));
            io.traces[0].write(at, 1 + dly::taps);
            float held[columns];
            engine.picture(held, columns, span);
            io.traces[1].write(held, columns);
        }
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mIn] = inLevel, m[mOut] = outLevel;
        for (int t = 0; t < dly::taps; ++t) m[mTap + t] = tapLevel[t], tapLevel[t] = 0.0f;
        inLevel = outLevel = 0.0f;
    }
    int wordsWith(int i) const override   // the times' words hang on SYNC, the rate's on its own
    {
        if (i == dly::gSync || i == dly::gTime || (i < dly::gSync && i % dly::tapParams == dly::tTime)) return 0;
        return i == dly::gLfoSync || i == dly::gRate ? 1 : i + 2;
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        const auto time = [&](double s) { s < 0.1 ? std::snprintf(out, size, "%.1f ms", s * 1000.0) : s < 1.0 ? std::snprintf(out, size, "%.0f ms", s * 1000.0) : std::snprintf(out, size, "%.2f s", s); };
        const auto hertz = [&](double f) { f < 1.0 ? std::snprintf(out, size, "%.2f Hz", f) : f < 10.0 ? std::snprintf(out, size, "%.1f Hz", f) : f < 1000.0 ? std::snprintf(out, size, "%.0f Hz", f) : std::snprintf(out, size, "%.1f kHz", f / 1000.0); };
        const auto percent = [&](double p) { std::snprintf(out, size, "%.0f %%", p * 100.0); };
        const auto octaves = [&](double o) { std::snprintf(out, size, "%+.1f", o); };
        const bool synced = v[dly::gSync] >= 0.5f;
        if (index < dly::gSync) {
            switch (index % dly::tapParams) {
            case dly::tTime: synced ? static_cast<void>(std::snprintf(out, size, "%s", dly::lengthOf(x).name)) : time(dly::seconds(x)); return;
            case dly::tLevel:
                if (value < 0.01f) std::snprintf(out, size, "OFF");
                else std::snprintf(out, size, "%+.1f dB", 40.0 * std::log10(x / 0.8));
                return;
            case dly::tPan:
                if (std::fabs(value) < 0.005f) std::snprintf(out, size, "MID");
                else std::snprintf(out, size, "%c %.0f", value < 0.0f ? 'L' : 'R', std::fabs(x) * 100.0);
                return;
            case dly::tCutoff: hertz(dly::cutoffHz(x)); return;
            case dly::tFeed:
            case dly::tReso:
            case dly::tMod: percent(x); return;
            default: return;
            }
        }
        switch (index) {
        case dly::gTime: synced ? static_cast<void>(std::snprintf(out, size, "%s", dly::factorOf(x).name)) : static_cast<void>(std::snprintf(out, size, "x %.2f", dly::timeFactor(x))); return;
        case dly::gGlide: time(dly::glideSeconds(x)); return;
        case dly::gLow: value < 0.001f ? static_cast<void>(std::snprintf(out, size, "OFF")) : hertz(dly::lowHz(x)); return;
        case dly::gHigh: value >= 0.999f ? static_cast<void>(std::snprintf(out, size, "OFF")) : hertz(dly::highHz(x)); return;
        case dly::gRate: v[dly::gLfoSync] >= 0.5f ? static_cast<void>(std::snprintf(out, size, "%s", dly::lengthOf(1.0 - x).name)) : hertz(dly::rateHz(x)); return;
        case dly::gDepth: time(dly::depthSeconds(x)); return;
        case dly::gLfoFilter: octaves(x * 4.0); return;
        case dly::gCutoff: octaves(x * 0.4 * std::log2(1000.0)); return;
        case dly::gPhase: std::snprintf(out, size, "%.0f", x * 180.0); return;
        case dly::gSpread: time(0.03 * x * x); return;
        case dly::gSend:
        case dly::gFeedback:
        case dly::gCross:
        case dly::gDrive:
        case dly::gReso:
        case dly::gDuck:
        case dly::gMix: percent(x); return;
        default: return;
        }
    }

private:
    static constexpr int columns = 256;
    dly::Engine engine;
    float v[dly::paramCount] = {};
    float rate = 48000.0f, inLevel = 0.0f, outLevel = 0.0f, tapLevel[dly::taps] = {};
    unsigned since = 0;
    double span = 1.0;   ///< seconds the picture shows
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
