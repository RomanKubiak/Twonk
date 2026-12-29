/// @file main.cpp
/// @brief grains: the GRAINS inserts - a live granulator (Granulator.hpp, after Boris) as a cell.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "Granulator.hpp"

namespace {

enum MeterId { mIn, mOut, meterCount };

void describe(cell::Descriptor& d)
{
    using namespace grains;
    std::snprintf(d.name, sizeof d.name, "grains");
    d.instances = 1;
    cell::setCategory(d, "granular");
    cell::setAudio(d, 2, 2, 1, 1);
    const auto real = [&d](const char* id, const char* label, const char* group, int p, float min = 0.0f, float max = 1.0f) {
        cell::addParam(d, id, label, group, min, max, defaults[static_cast<std::size_t>(p)]);
    };
    const auto index = [](int p) { return static_cast<int>(defaults[static_cast<std::size_t>(p)]); };
    real("density", "DENSITY", "START", pDensity, 0.04f);
    real("chance", "CHANCE", "START", pChance);
    real("jitter", "JITTER", "START", pJitter);
    cell::addOption(d, "sync", "SYNC", "START", {}, index(pSync), cell::toggle);
    cell::addOption(d, "note", "NOTE", "START", {"1/64", "1/32", "1/16", "1/8", "1/4", "1/2", "1/1"}, index(pNote), cell::combo);
    cell::addOption(d, "rhythm", "RHYTHM", "START", {"STRAIGHT", "DOTTED", "TRIPLET"}, index(pRhythm), cell::combo);
    real("length", "LENGTH", "GRAIN", pLength);
    real("length.rnd", "LEN RND", "GRAIN", pLengthRandom);
    real("shape", "SHAPE", "GRAIN", pShape, 0.0f, 2.0f);
    real("position", "POSITION", "PAST", pPosition);
    real("drift", "DRIFT", "PAST", pDrift);
    cell::addOption(d, "freeze", "FREEZE", "PAST", {}, index(pFreeze), cell::toggle);
    real("pitch", "PITCH", "PITCH", pPitch, -24.0f, 24.0f);
    real("pitch.rnd", "PITCH RND", "PITCH", pPitchRandom);
    real("reverse", "REVERSE", "PITCH", pReverse);
    real("pan", "SPREAD", "GRAIN", pPan);
    real("volume.rnd", "VOL RND", "GRAIN", pVolumeRandom);
    real("gain", "GAIN", "OUT", pGain, 0.0f, 1.5f);
    real("feedback", "FEEDBACK", "OUT", pFeedback);
    real("level", "LEVEL", "OUT", pLevel, 0.0f, 1.5f);
    real("mix", "MIX", "OUT", pMix);
    cell::addOption(d, "mute", "MUTE", "START", {}, index(pMute), cell::toggle);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

class Unit final : public cell::Processor {
public:
    Unit() { std::copy(grains::defaults.begin(), grains::defaults.end(), v); }
    void prepare(float sampleRate) override { unit.prepare(sampleRate); }
    void reset() override { unit.reset(); }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < grains::paramCount; ++i) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        float in = 0.0f, out = 0.0f;
        for (unsigned int i = 0; i < io.frames; ++i) {
            in = std::max(in, std::max(std::fabs(io.in[0][i]), std::fabs(io.in[1][i])));
            io.out[0][i] = io.in[0][i];
            io.out[1][i] = io.in[1][i];
        }
        unit.process(io.out[0], io.out[1], io.frames, v, io.transport.beat, io.transport.beatsPerFrame);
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
        using namespace grains;
        const double x = static_cast<double>(value);
        switch (index) {
        case pDensity: std::snprintf(out, size, "%.1f /s", static_cast<double>(grainsPerSecond(value, lengthMs(v[pLength])))); return;
        case pLength: std::snprintf(out, size, "%.0f ms", static_cast<double>(lengthMs(value))); return;
        case pShape: std::snprintf(out, size, "%s", value < 0.5f ? "PLUCK" : value < 1.5f ? "BELL" : "SWELL"); return;
        case pPosition: std::snprintf(out, size, "%.2f s", x * static_cast<double>(history)); return;
        case pDrift: std::snprintf(out, size, "%.2f s", x * x * static_cast<double>(history)); return;
        case pPitch: std::snprintf(out, size, "%+.1f st", x); return;
        case pPitchRandom: std::snprintf(out, size, "%.1f st", x * 12.0); return;
        case pFeedback: std::snprintf(out, size, "%.0f%%", x * 100.0 * static_cast<double>(maxFeedback)); return;
        case pSync:
        case pNote:
        case pRhythm:
        case pFreeze:
        case pMute: cell::Processor::paramText(index, value, out, size); return;
        default: std::snprintf(out, size, "%.0f%%", x * 100.0); return;
        }
    }

private:
    grains::Granulator unit;
    float v[grains::paramCount] = {};
    float inLevel = 0.0f, outLevel = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
