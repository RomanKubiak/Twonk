/// @file main.cpp
/// @brief tube2k2m: the 2K2M drum compressor (Tube2k2m.hpp, rev 2 of ../../2k2m, a circuit
///        simulation) as a cell. Stereo-linked: a signal path per channel, one sidechain for
///        both.
///
/// SIDECHAIN INTERNAL: the detector hears the unit's own output (feedback, as rev 2 is built).
/// EXTERNAL: it hears the slot's sidechain instead (inputs 2-3, the track the core's SC TRACK
/// names; silence while that is OFF). MIX and OUTPUT are not on the board.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>

#include "Cell.hpp"
#include "Tube2k2m.hpp"

namespace {

// the values, in this order (the core binds by id anyway)
enum Value { vInput, vThreshold, vAttack, vRelease, vDrive, vBias, vMix, vOutput, vHpf, vSidechain, vScreen, valueCount };
enum MeterId { mIn, mOut, mGain, meterCount };

float db(float value) { return -24.0f + 36.0f * value; }   // 0.667 is 0 dB
int option(float v, int count) { return std::clamp(static_cast<int>(std::lround(v)), 0, count - 1); }

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "tube2k2m");
    d.instances = 1;
    cell::setCategory(d, "compressor");
    cell::setAudio(d, 4, 2, 2, 1);   // the slot's pair, and the sidechain's
    cell::addParam(d, "input", "INPUT", "GAIN CELL", 0.0f, 1.0f, 2.0f / 3.0f);
    cell::addParam(d, "thresh", "THRESH", "DETECTOR", 0.0f, 1.0f, 0.6f);
    cell::addParam(d, "attack", "ATTACK", "DETECTOR", 0.0f, 1.0f, 0.15f);
    cell::addParam(d, "release", "RELEASE", "DETECTOR", 0.0f, 1.0f, 0.3f);
    cell::addParam(d, "drive", "DRIVE", "OUTPUT STAGE", 0.0f, 1.0f, 0.5f);
    cell::addParam(d, "bias", "BIAS", "GAIN CELL", 0.0f, 1.0f, 0.55f);
    cell::addParam(d, "mix", "MIX", "OUT", 0.0f, 1.0f, 1.0f);
    cell::addParam(d, "output", "OUTPUT", "OUT", 0.0f, 1.0f, 2.0f / 3.0f);
    cell::addOption(d, "sc.hpf", "SC HPF", "DETECTOR", {"90 Hz", "270 Hz"}, 0, cell::toggle);
    cell::addOption(d, "sidechain", "SIDECHAIN", "DETECTOR", {"INTERNAL", "EXTERNAL"}, 0, cell::toggle);
    cell::addOption(d, "screen", "SCREEN", "OUTPUT STAGE", {"CLEAN 75V", "CRUNCH 47V"}, 0, cell::toggle);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "reduction", cell::gain);
}

class Unit final : public cell::Processor {
public:
    void prepare(float sampleRate) override
    {
        fs = sampleRate > 0.0f ? sampleRate : 48000.0f;
        tube.prepare(fs);
    }
    void reset() override { tube.reset(); }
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
        k2m::Settings s;
        s.inputDb = db(v[vInput]);
        s.threshold = v[vThreshold];
        s.attack = v[vAttack];
        s.release = v[vRelease];
        s.drive = v[vDrive];
        s.bias = v[vBias];
        s.mix = v[vMix];
        s.outputDb = db(v[vOutput]);
        s.scHpf = option(v[vHpf], 2);
        s.external = option(v[vSidechain], 2) == 1;
        s.crunch = option(v[vScreen], 2) == 1;
        // EXTERNAL: the sidechain the core sends (a mono track on inputs 2 and 3; silence for none)
        const float reduction = tube.process(io.out[0], io.out[1], io.frames, s, s.external ? io.in[2] : nullptr);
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
        const auto ms = [&](float seconds) {
            if (seconds >= 1.0f) std::snprintf(out, size, "%.2f s", static_cast<double>(seconds));
            else if (seconds >= 0.01f) std::snprintf(out, size, "%.0f ms", static_cast<double>(seconds) * 1000.0);
            else std::snprintf(out, size, "%.1f ms", static_cast<double>(seconds) * 1000.0);
        };
        const k2m::Circuit& c = tube.circuit;
        switch (index) {
        case vInput:
        case vOutput: std::snprintf(out, size, "%+.1f dB", static_cast<double>(db(value))); return;
        case vAttack: ms((c.rAttMin + c.rAtt * value + 2000.0f) * c.ct); return;   // and about 2k of source, through T2
        case vRelease: ms((c.rRelMin + c.rRel * k2m::logTaper(value)) * c.ct); return;
        case vBias: std::snprintf(out, size, "%.2f V", static_cast<double>(c.biasMax * value)); return;
        case vThreshold:
        case vDrive:
        case vMix: std::snprintf(out, size, "%.0f%%", static_cast<double>(value) * 100.0); return;
        default: cell::Processor::paramText(index, value, out, size); return;
        }
    }

private:
    k2m::Unit tube;
    float fs = 48000.0f;
    float v[valueCount] = {2.0f / 3.0f, 0.6f, 0.15f, 0.3f, 0.5f, 0.55f, 1.0f, 2.0f / 3.0f, 0.0f, 0.0f, 0.0f};
    float inLevel = 0.0f, outLevel = 0.0f, gain = 1.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
