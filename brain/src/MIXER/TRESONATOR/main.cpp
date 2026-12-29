/// @file main.cpp
/// @brief tresonator: the T-RESONATOR inserts - two ladder filters and two delays in one feedback
///        network (Resonator.hpp, after the Jomox T-Resonator) as a cell. Its panel: panel.lua.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "Resonator.hpp"

namespace {

enum MeterId { mIn, mOut, mReduction, mUp, mDown, meterCount };

void describe(cell::Descriptor& d)
{
    using namespace tres;
    std::snprintf(d.name, sizeof d.name, "tresonator");
    d.instances = 1;
    cell::setCategory(d, "filter");
    cell::setAudio(d, 2, 2, 1, 1);
    const auto real = [&d](const char* id, const char* label, const char* group, int p, float min = 0.0f, float max = 1.0f) {
        cell::addParam(d, id, label, group, min, max, defaults[static_cast<std::size_t>(p)]);
    };
    real("gain", "GAIN", "IN", pGain);
    real("intensity", "INTENSITY", "LFO", pIntensity, -1.0f);
    real("lfo.rate", "LFO RATE", "LFO", pLfoRate);
    real("env.1", "ENV AMT 1", "LFO", pEnv1, -1.0f);
    real("env.2", "ENV AMT 2", "LFO", pEnv2, -1.0f);
    real("cutoff.1", "CUTOFF 1", "FILTERS", pCutoff1);
    real("cutoff.2", "CUTOFF 2", "FILTERS", pCutoff2);
    real("feedback.1", "FEEDBACK 1", "FILTERS", pFeedback1, -1.0f);
    real("feedback.2", "FEEDBACK 2", "FILTERS", pFeedback2, -1.0f);
    real("mix.21", "MIX 2-1", "MATRIX", pMix21, -1.0f);
    real("mix.12", "MIX 1-2", "MATRIX", pMix12, -1.0f);
    real("fm.21", "FM 2-1", "MATRIX", pFm21);
    real("fm.12", "FM 1-2", "MATRIX", pFm12);
    cell::addOption(d, "program", "PROGRAM", "DELAY", {"CHORUS", "FLANGER", "WAVEG 1", "WAVEG 2", "DELAY 1", "DELAY 2", "REVERB 1", "REVERB 2"},
                    static_cast<int>(defaults[pProgram]), cell::list);
    real("para.1", "PARA 1", "DELAY", pPara1);
    real("para.2", "PARA 2", "DELAY", pPara2);
    real("delay.in.1", "DELAY IN 1", "DELAY", pDelayIn1, -1.0f);
    real("delay.in.2", "DELAY IN 2", "DELAY", pDelayIn2, -1.0f);
    real("delay.fb.1", "DELAY FB 1", "DELAY", pDelayFb1);
    real("delay.fb.2", "DELAY FB 2", "DELAY", pDelayFb2);
    cell::addOption(d, "on", "ON", "OUT", {}, static_cast<int>(defaults[pOn]), cell::toggle);
    real("comp", "COMP", "OUT", pComp);
    real("level", "LEVEL", "OUT", pLevel, -24.0f, 12.0f);
    real("mix", "MIX", "OUT", pMix);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "reduction", cell::gain);
    cell::addMeter(d, "mod.up", cell::level);
    cell::addMeter(d, "mod.down", cell::level);
}

class Unit final : public cell::Processor {
public:
    Unit() { std::copy(tres::defaults.begin(), tres::defaults.end(), v); }
    void prepare(float sampleRate) override { unit.prepare(sampleRate); }
    void reset() override { unit.reset(); }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < tres::paramCount; ++i) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        for (unsigned int c = 0; c < 2; ++c) std::copy(io.in[c], io.in[c] + io.frames, io.out[c]);
        unit.process(io.out[0], io.out[1], io.frames, v);
        const tres::Resonator::Shown& s = unit.shown();
        m[mIn] = std::max(m[mIn], s.in);
        m[mReduction] = std::min(m[mReduction], s.reduction);
        m[mUp] = std::max(m[mUp], s.up);
        m[mDown] = std::max(m[mDown], s.down);
        for (unsigned int i = 0; i < io.frames; ++i) m[mOut] = std::max(m[mOut], std::max(std::fabs(io.out[0][i]), std::fabs(io.out[1][i])));
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        std::copy(m, m + meterCount, to);
        std::fill(m, m + meterCount, 0.0f);
        m[mReduction] = 1.0f;
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        using namespace tres;
        const double x = static_cast<double>(value);
        switch (index) {
        case pGain: std::snprintf(out, size, "%+.0f dB", static_cast<double>(gainDb(value))); return;
        case pLfoRate: hertz(lfoHz(value), out, size); return;
        case pCutoff1:
        case pCutoff2: hertz(cutoffHz(value), out, size); return;
        case pIntensity:
            if (std::fabs(x) < 0.005) std::snprintf(out, size, "OFF");
            else std::snprintf(out, size, "%s %.0f%%", x < 0 ? "ENV" : "LFO", std::fabs(x) * 100.0);
            return;
        case pPara1:
        case pPara2: {
            Scale scale;
            const float y = paraValue(static_cast<int>(std::lround(v[pProgram])), index == pPara1 ? 0 : 1, value, scale);
            const double z = static_cast<double>(y);
            if (scale == Scale::hertz) hertz(y, out, size);
            else if (scale == Scale::share) std::snprintf(out, size, "%.0f%%", z * 100.0);
            else if (scale == Scale::seconds) std::snprintf(out, size, "%.1f s", z);
            else std::snprintf(out, size, z < 10.0 ? "%.2f ms" : z < 100.0 ? "%.1f ms" : "%.0f ms", z);
            return;
        }
        case pProgram:
        case pOn: cell::Processor::paramText(index, value, out, size); return;
        case pLevel: std::snprintf(out, size, "%+.1f dB", x); return;
        case pEnv1:
        case pEnv2:
        case pFeedback1:
        case pFeedback2:
        case pMix21:
        case pMix12:
        case pDelayIn1:
        case pDelayIn2: std::snprintf(out, size, std::fabs(x) < 0.005 ? "0" : "%+.0f%%", x * 100.0); return;
        default: std::snprintf(out, size, "%.0f%%", x * 100.0); return;
        }
    }

private:
    using Scale = tres::Unit;
    static void hertz(float hz, char* out, std::size_t size)
    {
        const double x = static_cast<double>(hz);
        if (x >= 1000.0) std::snprintf(out, size, "%.1f kHz", x / 1000.0);
        else std::snprintf(out, size, x < 10.0 ? "%.2f Hz" : "%.0f Hz", x);
    }

    tres::Resonator unit;
    float v[tres::paramCount] = {};
    float m[meterCount] = {0.0f, 0.0f, 1.0f, 0.0f, 0.0f};
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
