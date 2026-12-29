/// @file main.cpp
/// @brief bbd: the bucket-brigade delay (BucketBrigade.hpp) as a cell - a chorus as it starts, a flanger
///        with FEEDBACK and a short TIME, an echo with a long one; on few STAGES it goes dark
///        and gritty, as the chips do.
///
/// TIME glides: each block it runs from where the last one ended to its new value, sample by
/// sample, so a moved knob or the core's modulation (one value a block) bends the pitch as
/// turning a BBD's clock does, without steps.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "BucketBrigade.hpp"
#include "runtime/Cell.hpp"

namespace {

enum MeterId { mIn, mOut, meterCount };
constexpr float defaults[bbd::paramCount] = {0.35f, 2.0f, 0.4f, 0.3f, 0.5f, 0.5f, 1.0f, 0.6f, 0.2f, 0.4f};

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "bbd");
    d.instances = 1;
    cell::setCategory(d, "delay");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addParam(d, "time", "TIME", "CHIP", 0.0f, 1.0f, defaults[bbd::pTime]);
    cell::addOption(d, "stages", "STAGES", "CHIP", {"256", "512", "1024", "2048", "4096"}, 2, cell::combo);   // 1024: an MN3007
    cell::addParam(d, "rate", "RATE", "LFO", 0.0f, 1.0f, defaults[bbd::pRate]);
    cell::addParam(d, "depth", "DEPTH", "LFO", 0.0f, 1.0f, defaults[bbd::pDepth]);
    cell::addParam(d, "feedback", "FEEDBACK", "CHIP", 0.0f, 1.0f, defaults[bbd::pFeedback]);
    cell::addParam(d, "mix", "MIX", "OUT", 0.0f, 1.0f, defaults[bbd::pMix]);
    cell::addParam(d, "spread", "SPREAD", "LFO", 0.0f, 1.0f, defaults[bbd::pSpread]);
    cell::addParam(d, "tone", "TONE", "OUT", 0.0f, 1.0f, defaults[bbd::pTone]);
    cell::addParam(d, "age", "AGE", "CHIP", 0.0f, 1.0f, defaults[bbd::pAge]);
    cell::addParam(d, "drive", "DRIVE", "CHIP", 0.0f, 1.0f, defaults[bbd::pDrive]);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

class Unit final : public cell::Processor {
public:
    Unit() { std::copy(defaults, defaults + bbd::paramCount, v); }
    void prepare(float sampleRate) override
    {
        chip.prepare(sampleRate > 0.0f ? sampleRate : 48000.0f);
        timeAt = -1.0f;
    }
    void reset() override
    {
        chip.reset();
        timeAt = -1.0f;
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < bbd::paramCount; ++i) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        float in = 0.0f, out = 0.0f;
        const float target = std::clamp(v[bbd::pTime], 0.0f, 1.0f);
        if (timeAt < 0.0f) timeAt = target;   // the first block starts where it is
        const float step = (target - timeAt) / static_cast<float>(std::max(io.frames, 1u));
        for (unsigned int i = 0; i < io.frames; ++i) {
            in = std::max(in, std::max(std::fabs(io.in[0][i]), std::fabs(io.in[1][i])));
            io.out[0][i] = io.in[0][i];
            io.out[1][i] = io.in[1][i];
            time[i] = timeAt + step * static_cast<float>(i + 1);
        }
        timeAt = target;
        chip.process(io.out[0], io.out[1], io.frames, v, time);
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
        switch (index) {
        case bbd::pTime: {
            const float s = bbd::timeSeconds(value);
            if (s >= 1.0f) std::snprintf(out, size, "%.2f s", static_cast<double>(s));
            else if (s >= 0.01f) std::snprintf(out, size, "%.0f ms", static_cast<double>(s) * 1000.0);
            else std::snprintf(out, size, "%.1f ms", static_cast<double>(s) * 1000.0);
            return;
        }
        case bbd::pRate: std::snprintf(out, size, "%.2f Hz", static_cast<double>(bbd::rateHz(value))); return;
        case bbd::pFeedback: std::snprintf(out, size, "%+.0f%%", static_cast<double>(bbd::feedbackAmount(value)) * 100.0); return;
        case bbd::pSpread: std::snprintf(out, size, "%.0f\xc2\xb0", static_cast<double>(value) * 180.0); return;
        case bbd::pTone: std::snprintf(out, size, "%.1f kHz", static_cast<double>(bbd::toneHz(value)) * 0.001); return;
        case bbd::pDepth:
        case bbd::pMix:
        case bbd::pAge:
        case bbd::pDrive: std::snprintf(out, size, "%.0f%%", static_cast<double>(value) * 100.0); return;
        default: cell::Processor::paramText(index, value, out, size); return;
        }
    }

private:
    bbd::Unit chip;
    float v[bbd::paramCount] = {};
    float timeAt = -1.0f;   ///< TIME where the last block ended (-1: none yet)
    float time[cell::maxFrames] = {};
    float inLevel = 0.0f, outLevel = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
