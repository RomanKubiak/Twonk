/// @file main.cpp
/// @brief ladder: JUCE 8's ladder filter (LadderFilter.hpp) as a cell, with a feedback loop
///        round it (the output back to the input, its DC taken out so it cannot lock up) and a
///        dry/wet mix.
///
/// The core's modulation comes as one value a block; the filter's own 50 ms smoothing of
/// CUTOFF and RESO turns that into a glide.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "Cell.hpp"
#include "LadderFilter.hpp"

namespace {

enum Value { vMode, vCutoff, vReso, vDrive, vFeedback, vMix, valueCount };
enum MeterId { mIn, mOut, meterCount };
constexpr float defaults[valueCount] = {1.0f, 0.75f, 0.2f, 0.0f, 0.0f, 1.0f};   // LP24
constexpr float pi = 3.14159265358979f;
constexpr float minCutoff = 20.0f;
constexpr float maxCutoff = 20000.0f;
constexpr float maxDrive = 10.0f;      ///< drive at the top of its range (1 at the bottom)
constexpr float maxFeedback = 1.2f;    ///< output fed back to the input at the top of the range
constexpr float dcHz = 10.0f;          ///< corner of the DC blocker in the feedback loop

float cutoffHz(float value) { return minCutoff * std::pow(maxCutoff / minCutoff, std::clamp(value, 0.0f, 1.0f)); }

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "ladder");
    d.instances = 1;
    cell::setCategory(d, "filter");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addOption(d, "mode", "MODE", "FILTER", {"LP12", "LP24", "HP12", "HP24", "BP12", "BP24"}, 1, cell::combo);
    cell::addParam(d, "cutoff", "CUTOFF", "FILTER", 0.0f, 1.0f, defaults[vCutoff]);
    cell::addParam(d, "reso", "RESO", "FILTER", 0.0f, 1.0f, defaults[vReso]);
    cell::addParam(d, "drive", "DRIVE", "DRIVE", 0.0f, 1.0f, defaults[vDrive]);
    cell::addParam(d, "feedback", "FEEDBACK", "DRIVE", 0.0f, 1.0f, defaults[vFeedback]);
    cell::addParam(d, "mix", "MIX", "OUT", 0.0f, 1.0f, defaults[vMix]);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

class Unit final : public cell::Processor {
public:
    void prepare(float sampleRate) override
    {
        fs = sampleRate > 0.0f ? sampleRate : 48000.0f;
        filter.setSampleRate(fs);
        apply();
        reset();
    }
    void reset() override
    {
        filter.reset();   // a fresh start is at its settings, not on a ramp towards them
        last.fill(0.0f);
        dc.fill(0.0f);
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < valueCount; ++i) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        float in = 0.0f, out = 0.0f;
        for (unsigned int i = 0; i < io.frames; ++i) {
            in = std::max(in, std::max(std::fabs(io.in[0][i]), std::fabs(io.in[1][i])));
            io.out[0][i] = io.in[0][i];
            io.out[1][i] = io.in[1][i];
        }
        apply();
        const float dcCoef = 1.0f - std::exp(-2.0f * pi * dcHz / fs);
        // a mono signal (every drum synth voice, mono samples) needs the filter once, not twice
        const bool mono = last[0] == last[1] && dc[0] == dc[1] && std::equal(io.out[0], io.out[0] + io.frames, io.out[1]);
        filter.processBlock(io.out[0], io.out[1], io.frames, mono, v[vFeedback] * maxFeedback, v[vMix], dcCoef, last, dc);
        for (unsigned int i = 0; i < io.frames; ++i) out = std::max(out, std::max(std::fabs(io.out[0][i]), std::fabs(io.out[1][i])));
        inLevel = std::max(inLevel, in);
        outLevel = std::max(outLevel, out);
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mIn] = inLevel;
        m[mOut] = outLevel;
        inLevel = outLevel = 0.0f;
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        if (index == vCutoff) {
            const float hz = cutoffHz(value);
            if (hz >= 1000.0f) std::snprintf(out, size, "%.1f kHz", static_cast<double>(hz) / 1000.0);
            else std::snprintf(out, size, "%.0f Hz", static_cast<double>(hz));
            return;
        }
        if (index == vReso || index == vDrive || index == vFeedback || index == vMix) {
            std::snprintf(out, size, "%.0f%%", static_cast<double>(value) * 100.0);
            return;
        }
        cell::Processor::paramText(index, value, out, size);
    }

private:
    void apply()
    {
        filter.setMode(std::clamp(static_cast<int>(std::lround(v[vMode])), 0, ladder::LadderFilter::modeCount - 1));
        filter.setCutoff(std::min(cutoffHz(v[vCutoff]), fs * 0.45f));
        filter.setResonance(v[vReso]);
        filter.setDrive(1.0f + v[vDrive] * (maxDrive - 1.0f));
    }

    ladder::LadderFilter filter;
    std::array<float, 2> last{}, dc{};   // the feedback loop's previous output, and its DC
    float fs = 48000.0f;
    float v[valueCount] = {defaults[0], defaults[1], defaults[2], defaults[3], defaults[4], defaults[5]};
    float inLevel = 0.0f, outLevel = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
