/// @file main.cpp
/// @brief comb: the COMB insert - NULL JSFX's Comb Filter (upstream/CombFilterDSP.hpp, MIT) as a cell.
///
/// Its engine is unchanged: a copy of the sound one period of FREQ late, added once (FWD) or fed back
/// (BACK), level-compensated, then GAIN; its values arrive on the JSFX's slider grid, as the plugin
/// rebuilds them. Added for an insert: MIX, and NOTE, which keeps FREQ on the nearest semitone so a
/// ringing comb plays in tune. Its eleven presets are in presets.txt.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "CombFilterDSP.hpp"

namespace {

enum ParamId { pFreq, pFeedback, pMode, pGain, pMix, pNote, paramCount };
enum MeterId { mIn, mOut, meterCount };

/// The JSFX's sliders: range, default and step (CombFilterSliders.hpp).
struct Range { double min, max, def, step; };
constexpr Range ranges[] = {{20.0, 20000.0, 500.0, 1.0}, {0.0, 0.99, 0.5, 0.01}, {0.0, 1.0, 0.0, 1.0}, {-12.0, 12.0, 0.0, 0.1}};

/// @brief A value as the JSFX keeps it: exactly its min, max or default, or on its step grid.
double slider(int i, float v)
{
    const Range& r = ranges[i];
    if (v == static_cast<float>(r.min)) return r.min;
    if (v == static_cast<float>(r.max)) return r.max;
    if (v == static_cast<float>(r.def)) return r.def;
    return std::fmax(r.min, std::fmin(r.max, r.min + std::round((static_cast<double>(v) - r.min) / r.step) * r.step));
}

/// @brief @p hz on the nearest equal-tempered note (A4 440 Hz).
double onNote(double hz) { return 440.0 * std::exp2(std::round(12.0 * std::log2(std::max(hz, 1.0) / 440.0)) / 12.0); }

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "comb");
    d.instances = 1;
    cell::setCategory(d, "filter");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addParam(d, "freq", "FREQ", "COMB", 20.0f, 20000.0f, 500.0f);
    cell::addParam(d, "feedback", "FEEDBACK", "COMB", 0.0f, 0.99f, 0.5f);
    cell::addOption(d, "mode", "MODE", "COMB", {"FWD", "BACK"}, 0, cell::radio);
    cell::addParam(d, "gain", "GAIN", "COMB", -12.0f, 12.0f, 0.0f);
    cell::addParam(d, "mix", "MIX", "OUT", 0.0f, 1.0f, 1.0f);
    cell::addOption(d, "note", "NOTE", "COMB", {}, 0, cell::toggle);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

class Unit final : public cell::Processor {
public:
    Unit()
    {
        for (int i = 0; i < 4; ++i) v[i] = static_cast<float>(ranges[i].def);
        v[pMix] = 1.0f, v[pNote] = 0.0f;
    }
    void prepare(float sampleRate) override
    {
        rate_ = sampleRate > 0.0f ? sampleRate : 48000.0;
        comb.setSampleRate(rate_);
        update();
    }
    void reset() override
    {
        comb.setSampleRate(rate());
        update();
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < paramCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
        update();
    }
    void process(const cell::Io& io) override
    {
        comb.process(io.in[0], io.in[1], io.out[0], io.out[1], io.frames);
        const float wet = std::clamp(v[pMix], 0.0f, 1.0f);
        for (unsigned int i = 0; i < io.frames; ++i) {
            in = std::max(in, std::max(std::fabs(io.in[0][i]), std::fabs(io.in[1][i])));
            if (wet < 1.0f)
                for (unsigned int c = 0; c < 2; ++c) io.out[c][i] = io.in[c][i] + (io.out[c][i] - io.in[c][i]) * wet;
            if (!std::isfinite(io.out[0][i]) || !std::isfinite(io.out[1][i])) {   // a NaN in: its line is cleared
                io.out[0][i] = io.out[1][i] = 0.0f;
                bad = true;
            }
            out = std::max(out, std::max(std::fabs(io.out[0][i]), std::fabs(io.out[1][i])));
        }
        if (bad) reset(), bad = false;
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mIn] = in, m[mOut] = out;
        in = out = 0.0f;
    }
    void paramText(int index, float value, char* text, std::size_t size) const override
    {
        switch (index) {
        case pFreq: {
            const double hz = v[pNote] > 0.5f ? onNote(slider(pFreq, value)) : slider(pFreq, value);
            if (hz >= 1000.0) std::snprintf(text, size, "%.2f kHz", hz / 1000.0);
            else std::snprintf(text, size, hz < 100.0 ? "%.1f Hz" : "%.0f Hz", hz);
            return;
        }
        case pFeedback: std::snprintf(text, size, "%.2f", slider(pFeedback, value)); return;
        case pGain: std::snprintf(text, size, "%+.1f dB", slider(pGain, value)); return;
        case pMix: std::snprintf(text, size, "%.0f%%", static_cast<double>(value) * 100.0); return;
        default: cell::Processor::paramText(index, value, text, size); return;
        }
    }

private:
    double rate() const { return rate_; }
    void update()
    {
        const double hz = slider(pFreq, v[pFreq]);
        comb.setParams(v[pNote] > 0.5f ? std::min(onNote(hz), 20000.0) : hz, slider(pFeedback, v[pFeedback]),
                       static_cast<int>(std::lround(slider(pMode, v[pMode]))), slider(pGain, v[pGain]));
    }

    nullcomb::CombProcessor comb;
    double rate_ = 48000.0;
    float v[paramCount] = {};
    float in = 0.0f, out = 0.0f;
    bool bad = false;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
