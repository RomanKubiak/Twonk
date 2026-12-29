/// @file main.cpp
/// @brief spring: the spring reverb tank (Spring.hpp: four dispersive springs) as a cell.
///
/// The values are the tank's own, in its order (spring::Param). SHAKE is a button: pressed,
/// it knocks the tank as a hand on a real one does.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "Spring.hpp"

namespace {

enum MeterId { mIn, mOut, meterCount };
constexpr float defaults[spring::paramCount] = {0.5f, 0.6f, 0.69f, 0.9f, 0.5f, 0.2f, 0.5f, 0.7f, 0.2f, 0.0f, 0.3f, 0.0f};

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "spring");
    d.instances = 1;
    cell::setCategory(d, "reverb");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addParam(d, "length", "LENGTH", "SPRINGS", 0.0f, 1.0f, defaults[spring::length]);
    cell::addParam(d, "decay", "DECAY", "SPRINGS", 0.0f, 1.0f, defaults[spring::decay]);
    cell::addParam(d, "damp", "DAMP", "SPRINGS", 0.0f, 1.0f, defaults[spring::damp]);
    cell::addParam(d, "shape", "SHAPE", "SPRINGS", 0.0f, 1.0f, defaults[spring::shape]);
    cell::addParam(d, "scatter", "SCATTER", "SPRINGS", 0.0f, 1.0f, defaults[spring::scatter]);
    cell::addParam(d, "chaos", "CHAOS", "SPRINGS", 0.0f, 1.0f, defaults[spring::chaos]);
    cell::addParam(d, "tone", "TONE", "OUT", 0.0f, 1.0f, defaults[spring::tone]);
    cell::addParam(d, "width", "WIDTH", "OUT", 0.0f, 1.0f, defaults[spring::width]);
    cell::addParam(d, "drive", "DRIVE", "IN", 0.0f, 1.0f, defaults[spring::drive]);
    cell::addParam(d, "predelay", "PREDELAY", "IN", 0.0f, 1.0f, defaults[spring::predelay]);
    cell::addParam(d, "mix", "MIX", "OUT", 0.0f, 1.0f, defaults[spring::mix]);
    cell::addOption(d, "shake", "SHAKE", "IN", {"-", "KNOCK"}, 0, cell::button);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

class Unit final : public cell::Processor {
public:
    Unit() { std::copy(defaults, defaults + spring::paramCount, v); }
    void prepare(float sampleRate) override { tank.prepare(sampleRate > 0.0f ? sampleRate : 48000.0f); }
    void reset() override { tank.reset(); }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < spring::paramCount; ++i) v[i] = values[i];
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
        const auto ms = [&](float s) {
            if (s >= 1.0f) std::snprintf(out, size, "%.2f s", static_cast<double>(s));
            else std::snprintf(out, size, "%.0f ms", static_cast<double>(s) * 1000.0);
        };
        switch (index) {
        case spring::length: ms(spring::lengthSeconds(value)); return;
        case spring::decay: ms(spring::decaySeconds(value)); return;
        case spring::damp: {
            const float hz = spring::dampHz(value);
            if (hz >= 1000.0f) std::snprintf(out, size, "%.1f kHz", static_cast<double>(hz) * 0.001);
            else std::snprintf(out, size, "%.0f Hz", static_cast<double>(hz));
            return;
        }
        case spring::shape: std::snprintf(out, size, "%+.2f", static_cast<double>(spring::shapeCoefficient(value))); return;
        case spring::tone: std::snprintf(out, size, "%+.1f dB", static_cast<double>(value - 0.5f) * 18.06); return;
        case spring::drive: std::snprintf(out, size, "%+.1f dB", static_cast<double>(spring::driveDb(value))); return;
        case spring::predelay: ms(spring::predelaySeconds(value)); return;
        case spring::scatter:
        case spring::chaos:
        case spring::width:
        case spring::mix: std::snprintf(out, size, "%.0f%%", static_cast<double>(value) * 100.0); return;
        default: cell::Processor::paramText(index, value, out, size); return;
        }
    }

private:
    spring::Tank tank;
    float v[spring::paramCount] = {};
    float inLevel = 0.0f, outLevel = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
