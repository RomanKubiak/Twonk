/// @file main.cpp
/// @brief plate: the REVERB inserts - Dattorro's plate (Plate.hpp) as a cell.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "Plate.hpp"

namespace {

enum MeterId { mIn, mOut, meterCount };
constexpr float defaults[plate::valueCount] = {0.6f, 0.4f, 0.1f, 0.8f, 0.3f, 0.3f};

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "plate");
    d.instances = 1;
    cell::setCategory(d, "reverb");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addParam(d, "decay", "DECAY", "TANK", 0.0f, 1.0f, defaults[plate::pDecay]);
    cell::addParam(d, "damp", "DAMP", "TANK", 0.0f, 1.0f, defaults[plate::pDamp]);
    cell::addParam(d, "predelay", "PREDELAY", "IN", 0.0f, 1.0f, defaults[plate::pPredelay]);
    cell::addParam(d, "size", "SIZE", "TANK", 0.0f, 1.0f, defaults[plate::pSize]);
    cell::addParam(d, "mod", "MOD", "TANK", 0.0f, 1.0f, defaults[plate::pMod]);
    cell::addParam(d, "mix", "MIX", "OUT", 0.0f, 1.0f, defaults[plate::pMix]);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

class Unit final : public cell::Processor {
public:
    void prepare(float sampleRate) override { tank.prepare(sampleRate > 0.0f ? sampleRate : 48000.0f); }
    void reset() override { tank.reset(); }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < plate::valueCount; ++i) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        float in = 0.0f, out = 0.0f;
        for (unsigned int i = 0; i < io.frames; ++i) {
            in = std::max(in, std::max(std::fabs(io.in[0][i]), std::fabs(io.in[1][i])));
            io.out[0][i] = io.in[0][i];
            io.out[1][i] = io.in[1][i];
        }
        tank.process(io.out[0], io.out[1], io.frames, v);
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
        if (index == plate::pPredelay) {
            std::snprintf(out, size, "%.0f ms", static_cast<double>(value * plate::maxPredelay) * 1000.0);
            return;
        }
        if (index >= 0 && index < plate::valueCount) {
            std::snprintf(out, size, "%.0f%%", static_cast<double>(value) * 100.0);
            return;
        }
        cell::Processor::paramText(index, value, out, size);
    }

private:
    plate::Plate tank;
    float v[plate::valueCount] = {defaults[0], defaults[1], defaults[2], defaults[3], defaults[4], defaults[5]};
    float inLevel = 0.0f, outLevel = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
