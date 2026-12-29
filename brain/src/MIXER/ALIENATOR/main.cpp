/// @file main.cpp
/// @brief alienator: the decimator after the Frostwave Sonic Alienator (Alienator.hpp) as a cell,
///        with an LFO on the transport's beat that moves the sample rate, the cutoff, the bits
///        or the drive.
///
/// The pedal's controls keep its names; the rhythm (a mode's LED blinking) gates the decimation
/// on the transport as it did in the core. The LFO is a cycle of LENGTH (or of the rhythm's
/// PERIOD) on the beat the block is heard at, so it lands on the bar; with the transport stopped
/// it runs on at the tempo. The 12-bit word's toggling bits, the gate and the LFO are meters,
/// for the panel's ring and its animation (panel.lua, which draws the pedal's face whole).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>

#include "Alienator.hpp"
#include "runtime/Cell.hpp"

namespace {

// the values, in this order (the core binds by id anyway)
enum Value { vDrive, vRate, vMode, vBits, vCutoff, vReso, vFilter, vOutput, vMix, vRhythm, vPeriod, vLfoDepth, vLfoTarget, vLfoShape, vLfoLength, valueCount };
enum Target { tRate, tCutoff, tBits, tDrive, targetCount };
enum Shape { sSine, sTriangle, sSaw, sSquare, sRandom, shapeCount };
constexpr int lengthCount = 8;
/// LENGTH: the rhythm's PERIOD, or a note value of its own (beats)
constexpr double lengthBeats[lengthCount] = {0.0, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0};

// the meters: bit.0 .. bit.11 (1 when it toggled), the gate, the LFO (0..1), in and out
constexpr int bitMeters = 12;
enum Meter { mGate = bitMeters, mLfo, mIn, mOut, meterCount };

/// How finely the LFO is stepped: the DSP takes its values a piece at a time.
constexpr unsigned int piece = 32;

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "alienator");
    d.instances = 1;
    cell::setCategory(d, "distortion");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addParam(d, "drive", "INPUT DRIVE", "PEDAL", 0.0f, 1.0f, 0.3f);
    cell::addParam(d, "rate", "SAMPLE RATE", "PEDAL", 0.0f, 1.0f, 0.85f);
    cell::addOption(d, "mode", "MODE", "PEDAL", {"MAGNITUDE", "BINARY", "FOLD I", "FOLD II", "FOLD III", "FOLD IV", "SWAP I", "SWAP II"}, 0);
    cell::addParam(d, "bits", "BITS", "PEDAL", 1.0f, 12.0f, 8.0f);
    cell::addParam(d, "cutoff", "CUTOFF", "PEDAL", 0.0f, 1.0f, 1.0f);
    cell::addParam(d, "reso", "RESO", "PEDAL", 0.0f, 1.0f, 0.2f);
    cell::addOption(d, "filter", "ORIENTATION", "PEDAL", {"PRE", "POST"}, 1, cell::toggle);
    cell::addParam(d, "output", "OUTPUT", "PEDAL", 0.0f, 1.0f, 2.0f / 3.0f);
    cell::addParam(d, "mix", "MIX", "PEDAL", 0.0f, 1.0f, 1.0f);
    cell::addOption(d, "rhythm", "RHYTHM", "PEDAL", {"STEADY", "BLINK"}, 0, cell::toggle);
    cell::addOption(d, "period", "PERIOD", "PEDAL", {"1/32", "1/16", "1/8T", "1/8", "1/4", "1/2", "1 BAR", "2 BARS"}, 3);
    cell::addParam(d, "lfo.depth", "DEPTH", "LFO", 0.0f, 1.0f, 0.0f);
    cell::addOption(d, "lfo.target", "TARGET", "LFO", {"RATE", "CUTOFF", "BITS", "DRIVE"}, 0, cell::radio);
    cell::addOption(d, "lfo.shape", "SHAPE", "LFO", {"SINE", "TRI", "SAW", "SQUARE", "S&H"}, 0, cell::radio);
    cell::addOption(d, "lfo.length", "LENGTH", "LFO", {"PERIOD", "1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS", "4 BARS"}, 5);
    static const char* bits[bitMeters] = {"bit.0", "bit.1", "bit.2", "bit.3", "bit.4", "bit.5", "bit.6", "bit.7", "bit.8", "bit.9", "bit.10", "bit.11"};
    for (const char* b : bits) cell::addMeter(d, b, cell::level);
    cell::addMeter(d, "gate", cell::level);
    cell::addMeter(d, "lfo", cell::level);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

int option(float v, int count) { return std::clamp(static_cast<int>(std::lround(v)), 0, count - 1); }
float normal(int index, int count) { return count > 1 ? static_cast<float>(index) / static_cast<float>(count - 1) : 0.0f; }

class Unit final : public cell::Processor {
public:
    void prepare(float sampleRate) override
    {
        fs = sampleRate > 0.0f ? sampleRate : 48000.0f;
        dsp.prepare(fs);
        reset();
    }
    void reset() override
    {
        dsp.reset();
        lfoBeat = 0.0;
        cycle = -1;
        held = 0.0f;
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < valueCount; ++i) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        const cell::Transport& t = io.transport;
        const bool running = (t.flags & cell::transportRunning) != 0;
        // the DSP's values, as the core kept them (Alienator.hpp's 0..1 and indices)
        float base[alien::paramCount];
        base[alien::drive] = v[vDrive];
        base[alien::rate] = v[vRate];
        base[alien::mode] = normal(option(v[vMode], alien::modeCount), alien::modeCount);
        base[alien::depth] = (std::clamp(v[vBits], 1.0f, 12.0f) - 1.0f) / 11.0f;
        base[alien::cutoff] = v[vCutoff];
        base[alien::reso] = v[vReso];
        base[alien::orient] = static_cast<float>(option(v[vFilter], 2));
        base[alien::output] = v[vOutput];
        base[alien::mix] = v[vMix];
        base[alien::rhythm] = static_cast<float>(option(v[vRhythm], 2));
        const int periodIndex = option(v[vPeriod], alien::periodCount);
        base[alien::period] = normal(periodIndex, alien::periodCount);
        const int lengthIndex = option(v[vLfoLength], lengthCount);
        const double length = lengthIndex == 0 ? alien::periodBeats(periodIndex) : lengthBeats[lengthIndex];
        const float depth = std::clamp(v[vLfoDepth], 0.0f, 1.0f);
        const int target = option(v[vLfoTarget], targetCount);
        const int shape = option(v[vLfoShape], shapeCount);
        static constexpr int targetValue[targetCount] = {alien::rate, alien::cutoff, alien::depth, alien::drive};

        // the LFO's beat: the transport's while it plays, its own count on while stopped
        if (running) lfoBeat = t.beat;
        float inPeak = 0.0f, outPeak = 0.0f;
        for (unsigned int i = 0; i < io.frames; ++i) {
            inPeak = std::max({inPeak, std::fabs(io.in[0][i]), std::fabs(io.in[1][i])});
            io.out[0][i] = io.in[0][i];
            io.out[1][i] = io.in[1][i];
        }
        for (unsigned int at = 0; at < io.frames; at += piece) {
            const unsigned int n = std::min(piece, io.frames - at);
            const float l = lfo(lfoBeat / length, shape);
            float values[alien::paramCount];
            std::copy(base, base + alien::paramCount, values);
            float& moved = values[targetValue[target]];
            moved = std::clamp(moved + depth * l, 0.0f, 1.0f);
            dsp.process(io.out[0] + at, io.out[1] + at, n, values, t.beat, t.beatsPerFrame, running);
            const std::uint32_t act = dsp.activity();
            toggles |= act & 0xFFFu;
            if (act & alien::gateBit) gateOn = true;
            lfoPeak = std::max(lfoPeak, depth > 0.0f ? 0.5f + 0.5f * l : 0.0f);
            lfoBeat += t.beatsPerFrame * n;
        }
        for (unsigned int i = 0; i < io.frames; ++i) outPeak = std::max({outPeak, std::fabs(io.out[0][i]), std::fabs(io.out[1][i])});
        inLevel = std::max(inLevel, inPeak);
        outLevel = std::max(outLevel, outPeak);
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        for (int b = 0; b < bitMeters; ++b) m[b] = (toggles >> b) & 1u ? 1.0f : 0.0f;
        m[mGate] = gateOn ? 1.0f : 0.0f;
        m[mLfo] = lfoPeak;
        m[mIn] = inLevel;
        m[mOut] = outLevel;
        toggles = 0;
        gateOn = false;
        lfoPeak = inLevel = outLevel = 0.0f;
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const auto hz = [&](float f) {
            if (f >= 1000.0f) std::snprintf(out, size, "%.2f kHz", static_cast<double>(f) * 0.001);
            else std::snprintf(out, size, "%.0f Hz", static_cast<double>(f));
        };
        switch (index) {
        case vDrive: std::snprintf(out, size, "+%.1f dB", static_cast<double>(alien::driveDb(value))); return;
        case vRate: hz(alien::rateHz(value)); return;
        case vBits: std::snprintf(out, size, "%d BITS", static_cast<int>(std::lround(std::clamp(value, 1.0f, 12.0f)))); return;
        case vCutoff: hz(alien::cutoffHz(value)); return;
        case vOutput: std::snprintf(out, size, "%+.1f dB", static_cast<double>(alien::outputDb(value))); return;
        case vReso:
        case vMix:
        case vLfoDepth: std::snprintf(out, size, "%.0f%%", static_cast<double>(value) * 100.0); return;
        case vMode: std::snprintf(out, size, "%s", alien::modeName(option(value, alien::modeCount))); return;
        case vPeriod: std::snprintf(out, size, "%s", alien::periodName(option(value, alien::periodCount))); return;
        case vFilter: std::snprintf(out, size, "%s", option(value, 2) ? "POST" : "PRE"); return;
        case vRhythm: std::snprintf(out, size, "%s", option(value, 2) ? "BLINK" : "STEADY"); return;
        case vLfoTarget: {
            static const char* names[targetCount] = {"RATE", "CUTOFF", "BITS", "DRIVE"};
            std::snprintf(out, size, "%s", names[option(value, targetCount)]);
            return;
        }
        case vLfoShape: {
            static const char* names[shapeCount] = {"SINE", "TRI", "SAW", "SQUARE", "S&H"};
            std::snprintf(out, size, "%s", names[option(value, shapeCount)]);
            return;
        }
        case vLfoLength: {
            static const char* names[lengthCount] = {"PERIOD", "1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS", "4 BARS"};
            std::snprintf(out, size, "%s", names[option(value, lengthCount)]);
            return;
        }
        default: cell::Processor::paramText(index, value, out, size); return;
        }
    }

private:
    /// @brief The LFO at @p cycles (whole cycles since the beat's start): -1..1.
    float lfo(double cycles, int shape)
    {
        const double whole = std::floor(cycles);
        const float p = static_cast<float>(cycles - whole);
        switch (shape) {
        case sTriangle: return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
        case sSaw: return 2.0f * p - 1.0f;
        case sSquare: return p < 0.5f ? 1.0f : -1.0f;
        case sRandom: {
            const auto c = static_cast<std::int64_t>(whole);
            if (c != cycle) {   // a new value each cycle, the same for the same cycle (a hash, not a state)
                cycle = c;
                std::uint64_t x = static_cast<std::uint64_t>(c) * 0x9E3779B97F4A7C15ull;
                x ^= x >> 31;
                x *= 0xBF58476D1CE4E5B9ull;
                x ^= x >> 29;
                held = static_cast<float>(x >> 40) / static_cast<float>(1u << 24) * 2.0f - 1.0f;
            }
            return held;
        }
        default: return std::sin(6.28318530718f * p);
        }
    }

    alien::Unit dsp;
    float fs = 48000.0f;
    float v[valueCount] = {0.3f, 0.85f, 0.0f, 8.0f, 1.0f, 0.2f, 1.0f, 2.0f / 3.0f, 1.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 5.0f};
    double lfoBeat = 0.0;
    std::int64_t cycle = -1;
    float held = 0.0f;
    // the meters since the core last took them
    std::uint32_t toggles = 0;
    bool gateOn = false;
    float lfoPeak = 0.0f, inLevel = 0.0f, outLevel = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
