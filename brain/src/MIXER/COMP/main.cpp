/// @file main.cpp
/// @brief comp: the COMP inserts - the compressor (Compressor.hpp, the channel strip's own) as
///        a cell.
///
/// SIDECHAIN INTERNAL: the detector hears the signal. EXTERNAL: it hears the slot's sidechain
/// instead (inputs 2-3, the track the core's SC TRACK names; silence while that is OFF, so
/// nothing is compressed).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "Compressor.hpp"

namespace {

enum Value { vSidechain = fx::compValueCount, valueCount };
enum MeterId { mIn, mOut, mGain, meterCount };

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "comp");
    d.instances = 1;
    cell::setCategory(d, "compressor");
    cell::setAudio(d, 4, 2, 2, 1);   // the slot's pair, and the sidechain's
    cell::addParam(d, "thresh", "THRESH", "DETECTOR", 0.0f, 1.0f, fx::compDefaults[fx::compThreshold]);
    cell::addParam(d, "ratio", "RATIO", "DETECTOR", 0.0f, 1.0f, fx::compDefaults[fx::compRatio]);
    cell::addParam(d, "attack", "ATTACK", "DETECTOR", 0.0f, 1.0f, fx::compDefaults[fx::compAttack]);
    cell::addParam(d, "release", "RELEASE", "DETECTOR", 0.0f, 1.0f, fx::compDefaults[fx::compRelease]);
    cell::addParam(d, "makeup", "MAKEUP", "OUT", 0.0f, 1.0f, fx::compDefaults[fx::compMakeup]);
    cell::addParam(d, "mix", "MIX", "OUT", 0.0f, 1.0f, fx::compDefaults[fx::compMix]);
    cell::addOption(d, "sidechain", "SIDECHAIN", "DETECTOR", {"INTERNAL", "EXTERNAL"}, 0, cell::toggle);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "reduction", cell::gain);
}

class Unit final : public cell::Processor {
public:
    void prepare(float sampleRate) override { comp.setSampleRate(sampleRate > 0.0f ? sampleRate : 48000.0f); }
    void reset() override { comp.reset(); }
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
        const bool external = std::lround(v[vSidechain]) == 1;
        const float reduction = comp.process(io.out[0], io.out[1], io.frames, v, external ? io.in[2] : nullptr);
        for (unsigned int i = 0; i < io.frames; ++i) out = std::max(out, std::max(std::fabs(io.out[0][i]), std::fabs(io.out[1][i])));
        inLevel = std::max(inLevel, in);
        outLevel = std::max(outLevel, out);
        gain = std::min(gain, std::pow(10.0f, -std::max(reduction, 0.0f) / 20.0f));
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mIn] = inLevel;
        m[mOut] = outLevel;
        m[mGain] = gain;
        inLevel = outLevel = 0.0f;
        gain = 1.0f;
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        if (index >= 0 && index < fx::compValueCount) fx::compText(index, value, out, size);
        else cell::Processor::paramText(index, value, out, size);
    }

private:
    fx::Compressor comp;
    float v[valueCount] = {fx::compDefaults[0], fx::compDefaults[1], fx::compDefaults[2],
                           fx::compDefaults[3], fx::compDefaults[4], fx::compDefaults[5], 0.0f};
    float inLevel = 0.0f, outLevel = 0.0f, gain = 1.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
