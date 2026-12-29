/// @file main.cpp
/// @brief glitch: the GLITCH inserts - a step sequencer of thirteen glitch effects (Glitcher.hpp) as a
///        cell. Its panel: panel.lua.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "Glitcher.hpp"

namespace {

enum MeterId { mEffect, mStep, mIn, mOut, meterCount };

void describe(cell::Descriptor& d)
{
    using namespace glitch;
    std::snprintf(d.name, sizeof d.name, "glitch");
    d.instances = 1;
    cell::setCategory(d, "glitch");
    cell::setAudio(d, 2, 2, 1, 1);
    const auto real = [&d](const char* id, const char* label, const char* group, int p, float min = 0.0f, float max = 1.0f) {
        cell::addParam(d, id, label, group, min, max, defaults[static_cast<std::size_t>(p)]);
    };
    const auto index = [](int p) { return static_cast<int>(defaults[static_cast<std::size_t>(p)]); };
    const auto size = [&](const char* id, const char* label, const char* group, int p) {
        cell::addOption(d, id, label, group, {"4", "2", "1", "1/2", "1/3", "1/4", "1/6", "1/8"}, index(p), cell::combo);
    };
    cell::addOption(d, "run", "SEQ", "SEQ", {}, index(pRun), cell::toggle);
    cell::addOption(d, "pattern", "PATTERN", "SEQ", {"A", "B", "C", "D"}, index(pPattern), cell::radio);
    real("length", "LENGTH", "SEQ", pLength, 1.0f, static_cast<float>(steps));
    cell::addOption(d, "step", "STEP", "SEQ", {"1/32", "1/16", "1/8T", "1/8"}, index(pStep), cell::combo);
    real("amount", "AMOUNT", "SEQ", pAmount);
    real("seed", "SEED", "SEQ", pSeed, 0.0f, 99.0f);
    real("smooth", "SMOOTH", "OUT", pSmooth);
    real("shape", "SHAPE", "OUT", pShape, -1.0f);
    real("mix", "MIX", "OUT", pMix);
    real("level", "LEVEL", "OUT", pLevel, -24.0f, 12.0f);
    real("hold", "HOLD", "PAD", pHold, 0.0f, static_cast<float>(glitch::random - 1));
    real("stop", "STOP", "TAPE", pStop);
    real("spin", "SPIN UP", "TAPE", pSpin);
    real("freq", "FREQ", "RING", pFreq);
    real("sweep", "SWEEP", "RING", pSweep, -1.0f);
    size("repeat", "REPEAT", "RETRIG", pRepeat);
    real("pitch", "PITCH", "RETRIG", pPitch, -12.0f, 12.0f);
    real("decay", "DECAY", "RETRIG", pDecay);
    size("slice", "SLICE", "SHUFFLE", pSlice);
    real("reach", "REACH", "SHUFFLE", pReach, 1.0f, 16.0f);
    size("back", "SLICE", "REVERSE", pBack);
    real("speed", "SPEED", "REVERSE", pSpeed, 0.5f, 2.0f);
    real("rate", "RATE", "CRUSH", pRate);
    real("bits", "BITS", "CRUSH", pBits, 1.0f, 12.0f);
    cell::addOption(d, "mode", "MODE", "CRUSH", {"MAGNITUDE", "BINARY", "FOLD I", "FOLD II", "FOLD III", "FOLD IV", "SWAP I", "SWAP II"},
                    index(pMode), cell::combo);
    size("gate", "PULSE", "GATE", pGate);
    real("width", "WIDTH", "GATE", pWidth, 0.05f);
    size("time", "TIME", "ECHO", pTime);
    real("feedback", "FEEDBACK", "ECHO", pFeedback);
    real("stretch", "STRETCH", "STRETCH", pStretch, 1.0f, 8.0f);
    real("grain", "GRAIN", "STRETCH", pGrain, 10.0f, 200.0f);
    cell::addOption(d, "model", "MODEL", "DRIVE", {"CLIP", "DIODE", "GERM", "RAT", "MUFF", "FOLD", "TBEND"}, index(pModel), cell::combo);
    real("drive", "DRIVE", "DRIVE", pDrive);
    real("tone", "TONE", "DRIVE", pTone);
    real("clock", "TIME", "BBD", pClock);
    real("depth", "DEPTH", "BBD", pDepth);
    real("regen", "REGEN", "BBD", pRegen);
    real("coil", "LENGTH", "SPRING", pCoil);
    real("tail", "DECAY", "SPRING", pTail);
    real("splash", "SPLASH", "SPRING", pSplash);
    real("drop", "DROP", "DROP", pDrop, drop::minShift, drop::maxShift);
    real("glide", "GLIDE", "DROP", pGlide);
    for (int p = 0; p < patterns; ++p)
        for (int i = 0; i < valuesPerPattern; ++i) {
            char id[16], label[32];
            const char group[2] = {static_cast<char>('A' + p), '\0'};
            std::snprintf(id, sizeof id, "%c.%d", 'a' + p, i + 1);
            std::snprintf(label, sizeof label, "%d-%d", i * stepsPerValue + 1, (i + 1) * stepsPerValue);
            real(id, label, group, pSteps + p * valuesPerPattern + i, 0.0f, valueTop);
        }
    cell::addMeter(d, "effect", cell::level);
    cell::addMeter(d, "step", cell::level);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

class Unit final : public cell::Processor {
public:
    Unit() { std::copy(glitch::defaults.begin(), glitch::defaults.end(), v); }
    void prepare(float sampleRate) override { unit.prepare(sampleRate); }
    void reset() override { unit.reset(); }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < glitch::paramCount; ++i) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        for (unsigned int c = 0; c < 2; ++c) {
            std::copy(io.in[c], io.in[c] + io.frames, io.out[c]);
            for (unsigned int i = 0; i < io.frames; ++i) m[mIn] = std::max(m[mIn], std::fabs(io.in[c][i]));
        }
        unit.process(io.out[0], io.out[1], io.frames, v, io.transport.beat, io.transport.beatsPerFrame);
        for (unsigned int c = 0; c < 2; ++c)
            for (unsigned int i = 0; i < io.frames; ++i) m[mOut] = std::max(m[mOut], std::fabs(io.out[c][i]));
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        m[mEffect] = static_cast<float>(unit.effect());
        m[mStep] = static_cast<float>(unit.step());
        std::copy(m, m + meterCount, to);
        std::fill(m, m + meterCount, 0.0f);
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        using namespace glitch;
        const double x = static_cast<double>(value);
        if (index >= pSteps && index < paramCount) {
            char four[stepsPerValue + 1];
            written(value, four);
            std::snprintf(out, size, "%s", four);
            return;
        }
        switch (index) {
        case pLength:
        case pSeed:
        case pReach: std::snprintf(out, size, "%.0f", x); return;
        case pHold:
            if (x < 0.5) std::snprintf(out, size, "OFF");
            else std::snprintf(out, size, "%.0f", x);
            return;
        case pAmount:
        case pSmooth:
        case pMix:
        case pStop:
        case pSpin:
        case pDecay:
        case pSpeed:
        case pWidth:
        case pDrive:
        case pTone:
        case pDepth:
        case pRegen:
        case pSplash:
        case pGlide:
        case pFeedback: std::snprintf(out, size, "%.0f%%", x * 100.0); return;
        case pShape:
            if (std::fabs(x) < 0.005) std::snprintf(out, size, "FLAT");
            else std::snprintf(out, size, "%s %.0f%%", x < 0.0 ? "FADE" : "SWELL", std::fabs(x) * 100.0);
            return;
        case pSweep: std::snprintf(out, size, "%+.1f OCT", x * 3.0); return;
        case pLevel: std::snprintf(out, size, "%+.1f dB", x); return;
        case pFreq: hertz(ringHz(value), out, size); return;
        case pRate: hertz(alien::rateHz(value), out, size); return;
        case pClock: std::snprintf(out, size, "%.1f ms", 1000.0 * static_cast<double>(bbd::timeSeconds(value))); return;
        case pCoil: std::snprintf(out, size, "%.0f ms", 1000.0 * static_cast<double>(spring::lengthSeconds(value))); return;
        case pTail: std::snprintf(out, size, "%.1f s", static_cast<double>(spring::decaySeconds(value))); return;
        case pDrop: std::snprintf(out, size, "%+.0f ST", x); return;
        case pPitch: std::snprintf(out, size, "%+.1f ST", x); return;
        case pBits: std::snprintf(out, size, "%.0f BIT", x); return;
        case pStretch: std::snprintf(out, size, "%.1f X", x); return;
        case pGrain: std::snprintf(out, size, "%.0f ms", x); return;
        default: cell::Processor::paramText(index, value, out, size); return;
        }
    }

private:
    static void hertz(float hz, char* out, std::size_t size)
    {
        const double x = static_cast<double>(hz);
        if (x >= 1000.0) std::snprintf(out, size, "%.1f kHz", x / 1000.0);
        else std::snprintf(out, size, "%.0f Hz", x);
    }

    glitch::Glitcher unit;
    float v[glitch::paramCount] = {};
    float m[meterCount] = {};
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
