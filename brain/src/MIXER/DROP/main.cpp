/// @file main.cpp
/// @brief drop: the DROP inserts - a drop-tune pedal's pitch shifter (DropShifter.hpp) as a cell,
///        lo-fi on purpose.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "DropShifter.hpp"

namespace {

enum MeterId { mIn, mOut, meterCount };

void describe(cell::Descriptor& d)
{
    using namespace drop;
    std::snprintf(d.name, sizeof d.name, "drop");
    d.instances = 1;
    cell::setCategory(d, "pitch");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addParam(d, "shift", "SHIFT", "PITCH", minShift, maxShift, defaults[pShift]);
    cell::addParam(d, "fine", "FINE", "PITCH", -50.0f, 50.0f, defaults[pFine]);
    cell::addOption(d, "step", "STEP", "PITCH", {"SEMI", "FREE"}, static_cast<int>(defaults[pStep]), cell::toggle);
    cell::addOption(d, "on", "DROP", "PEDAL", {"OFF", "ON"}, static_cast<int>(defaults[pOn]), cell::toggle);
    cell::addParam(d, "glide", "GLIDE", "PEDAL", 0.0f, 1.0f, defaults[pGlide]);
    cell::addParam(d, "window", "WINDOW", "SPLICE", minWindow, maxWindow, defaults[pWindow]);
    cell::addOption(d, "splice", "SPLICE", "SPLICE", {"SMART", "RAW"}, static_cast<int>(defaults[pSplice]), cell::toggle);
    cell::addParam(d, "rate", "RATE", "LOFI", minRate, maxRate, defaults[pRate]);
    cell::addParam(d, "bits", "BITS", "LOFI", minBits, maxBits, defaults[pBits]);
    cell::addParam(d, "tone", "TONE", "OUT", 0.0f, 1.0f, defaults[pTone]);
    cell::addParam(d, "mix", "MIX", "OUT", 0.0f, 1.0f, defaults[pMix]);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

class Unit final : public cell::Processor {
public:
    Unit() { std::copy(drop::defaults.begin(), drop::defaults.end(), v); }
    void prepare(float sampleRate) override { shifter.prepare(sampleRate); }
    void reset() override { shifter.reset(); }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < drop::paramCount; ++i) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        float in = 0.0f, out = 0.0f;
        for (unsigned int i = 0; i < io.frames; ++i) {
            in = std::max(in, std::max(std::fabs(io.in[0][i]), std::fabs(io.in[1][i])));
            io.out[0][i] = io.in[0][i];
            io.out[1][i] = io.in[1][i];
        }
        shifter.process(io.out[0], io.out[1], io.frames, v);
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
        const double x = static_cast<double>(value);
        switch (index) {
        case drop::pShift:
            if (v[drop::pStep] < 0.5f) std::snprintf(out, size, "%+d st", static_cast<int>(std::lround(value)));
            else std::snprintf(out, size, "%+.2f st", x);
            return;
        case drop::pFine: std::snprintf(out, size, "%+.0f ct", x); return;
        case drop::pGlide: std::snprintf(out, size, "%.0f ms/oct", x * x * static_cast<double>(drop::maxGlide) * 1000.0); return;
        case drop::pWindow: std::snprintf(out, size, "%.0f ms", x); return;
        case drop::pRate:
            if (value >= drop::maxRate) std::snprintf(out, size, "OFF");
            else std::snprintf(out, size, "%.1f kHz", x);
            return;
        case drop::pBits:
            if (value >= drop::maxBits) std::snprintf(out, size, "OFF");
            else std::snprintf(out, size, "%.1f", x);
            return;
        case drop::pTone: std::snprintf(out, size, "%.1f kHz", static_cast<double>(drop::toneHz(value)) * 0.001); return;
        case drop::pMix: std::snprintf(out, size, "%.0f%%", x * 100.0); return;
        default: cell::Processor::paramText(index, value, out, size); return;
        }
    }

private:
    drop::Shifter shifter;
    float v[drop::paramCount] = {};
    float inLevel = 0.0f, outLevel = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
