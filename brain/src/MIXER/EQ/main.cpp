/// @file main.cpp
/// @brief eq: the EQ inserts - the console EQ (Equalizer.hpp, the channel strip's own) as a cell.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "Equalizer.hpp"

namespace {

enum MeterId { mIn, mOut, meterCount };

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "eq");
    d.instances = 1;
    cell::setCategory(d, "eq");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addParam(d, "low", "LOW", "BANDS", 0.0f, 1.0f, fx::eqDefaults[fx::eqLow]);
    cell::addParam(d, "mid", "MID", "BANDS", 0.0f, 1.0f, fx::eqDefaults[fx::eqMid]);
    cell::addParam(d, "midfreq", "MID FREQ", "BANDS", 0.0f, 1.0f, fx::eqDefaults[fx::eqMidFreq]);
    cell::addParam(d, "high", "HIGH", "BANDS", 0.0f, 1.0f, fx::eqDefaults[fx::eqHigh]);
    cell::addParam(d, "locut", "LOW CUT", "CUTS", 0.0f, 1.0f, fx::eqDefaults[fx::eqLowCut]);
    cell::addParam(d, "hicut", "HIGH CUT", "CUTS", 0.0f, 1.0f, fx::eqDefaults[fx::eqHighCut]);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

class Unit final : public cell::Processor {
public:
    void prepare(float sampleRate) override { eq.setSampleRate(sampleRate > 0.0f ? sampleRate : 48000.0f); }
    void reset() override { eq.reset(); }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < fx::eqValueCount; ++i) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        float in = 0.0f, out = 0.0f;
        for (unsigned int i = 0; i < io.frames; ++i) {
            in = std::max(in, std::max(std::fabs(io.in[0][i]), std::fabs(io.in[1][i])));
            io.out[0][i] = io.in[0][i];
            io.out[1][i] = io.in[1][i];
        }
        eq.configure(v);
        eq.process(io.out[0], io.out[1], io.frames);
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
        if (index >= 0 && index < fx::eqValueCount) fx::eqText(index, value, out, size);
        else cell::Processor::paramText(index, value, out, size);
    }

private:
    fx::Equalizer eq;
    float v[fx::eqValueCount] = {fx::eqDefaults[0], fx::eqDefaults[1], fx::eqDefaults[2],
                                 fx::eqDefaults[3], fx::eqDefaults[4], fx::eqDefaults[5]};
    float inLevel = 0.0f, outLevel = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
