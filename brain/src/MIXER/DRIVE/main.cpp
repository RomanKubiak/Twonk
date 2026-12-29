/// @file main.cpp
/// @brief drive: the DRIVE inserts as a cell - the odyssey board's drive models (Drive.hpp,
///        shared with its firmware) and the Tone Bender MkII (ToneBender.hpp, the Pro-One's),
///        one shaper per channel as the board runs one per voice.
///
/// GATE, LO CUT and HI CUT are the Tone Bender's, put round every model (0: out of the way).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "Drive.hpp"
#include "ToneBender.hpp"

namespace {

enum Value { vModel, vDrive, vTone, vLevel, vMix, vGate, vLoCut, vHiCut, valueCount };
enum MeterId { mIn, mOut, meterCount };
constexpr int toneBenderModel = 6;   ///< TBEND: the Tone Bender MkII, not one of the odyssey board's
constexpr float defaults[valueCount] = {3.0f, 0.5f, 0.5f, 0.7f, 1.0f, 0.0f, 0.0f, 0.0f};   // RAT

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "drive");
    d.instances = 1;
    cell::setCategory(d, "distortion");
    cell::setAudio(d, 2, 2, 1, 1);
    // the board's models, in its own order, without its NONE; then the Tone Bender
    cell::addOption(d, "model", "MODEL", "PEDAL", {"CLIP", "DIODE", "GERM", "RAT", "MUFF", "FOLD", "TBEND"}, 3, cell::combo);
    cell::addParam(d, "drive", "DRIVE", "PEDAL", 0.0f, 1.0f, defaults[vDrive]);
    cell::addParam(d, "tone", "TONE", "PEDAL", 0.0f, 1.0f, defaults[vTone]);
    cell::addParam(d, "level", "LEVEL", "PEDAL", 0.0f, 1.0f, defaults[vLevel]);
    cell::addParam(d, "mix", "MIX", "OUT", 0.0f, 1.0f, defaults[vMix]);
    cell::addParam(d, "gate", "GATE", "FRAME", 0.0f, 1.0f, defaults[vGate]);
    cell::addParam(d, "locut", "LO CUT", "FRAME", 0.0f, 1.0f, defaults[vLoCut]);
    cell::addParam(d, "hicut", "HI CUT", "FRAME", 0.0f, 1.0f, defaults[vHiCut]);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

class Unit final : public cell::Processor {
public:
    void prepare(float sampleRate) override
    {
        fs = sampleRate > 0.0f ? sampleRate : 48000.0f;
        reset();
    }
    void reset() override
    {
        driveLeft.init(fs);
        driveRight.init(fs);
        benderLeft.init(fs);
        benderRight.init(fs);
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < valueCount; ++i) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        float in = 0.0f, out = 0.0f;
        for (unsigned int i = 0; i < io.frames; ++i)
            in = std::max(in, std::max(std::fabs(io.in[0][i]), std::fabs(io.in[1][i])));
        const int model = std::clamp(static_cast<int>(std::lround(v[vModel])), 0, toneBenderModel);
        const bool bender = model == toneBenderModel;
        odyssey::DrivePatch patch;
        patch.model = bender ? odyssey::DriveModel::none : static_cast<odyssey::DriveModel>(1 + model);
        patch.drive = v[vDrive];
        patch.tone = v[vTone];
        patch.level = v[vLevel];
        for (ToneBender* b : {&benderLeft, &benderRight})
            b->set(v[vDrive], v[vTone], v[vLevel], v[vGate], v[vLoCut], v[vHiCut]);
        const bool frame = v[vGate] > 0.001f || v[vLoCut] > 0.001f || v[vHiCut] > 0.001f;
        const float mix = v[vMix];
        const auto shape = [&](float x, odyssey::Drive& d, ToneBender& b) {
            if (bender) return b.process(x);
            if (!frame) return d.process(x, patch);
            return b.post(d.process(b.pre(x), patch));
        };
        // a mono signal (every drum synth voice) needs the shaper once, not twice
        const bool mono = std::equal(io.in[0], io.in[0] + io.frames, io.in[1]);
        for (unsigned int i = 0; i < io.frames; ++i) {
            const float l = io.in[0][i];
            io.out[0][i] = l + mix * (shape(l, driveLeft, benderLeft) - l);
            if (mono) {
                io.out[1][i] = io.out[0][i];
            } else {
                const float r = io.in[1][i];
                io.out[1][i] = r + mix * (shape(r, driveRight, benderRight) - r);
            }
            out = std::max(out, std::max(std::fabs(io.out[0][i]), std::fabs(io.out[1][i])));
        }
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
        const auto hz = [&](float f) {
            if (f >= 1000.0f) std::snprintf(out, size, "%.1f kHz", static_cast<double>(f) / 1000.0);
            else std::snprintf(out, size, "%.0f Hz", static_cast<double>(f));
        };
        switch (index) {
        case vGate:
            if (value <= 0.001f) std::snprintf(out, size, "OFF");
            else std::snprintf(out, size, "%.0f dB", static_cast<double>(ToneBender::gateDb(value)));
            return;
        case vLoCut: if (value <= 0.001f) std::snprintf(out, size, "OFF"); else hz(ToneBender::loCutHz(value)); return;
        case vHiCut: if (value <= 0.001f) std::snprintf(out, size, "OFF"); else hz(ToneBender::hiCutHz(value)); return;
        case vDrive:
        case vTone:
        case vLevel:
        case vMix: std::snprintf(out, size, "%.0f%%", static_cast<double>(value) * 100.0); return;
        default: cell::Processor::paramText(index, value, out, size); return;
        }
    }

private:
    odyssey::Drive driveLeft, driveRight;
    ToneBender benderLeft, benderRight;
    float fs = 48000.0f;
    float v[valueCount] = {defaults[0], defaults[1], defaults[2], defaults[3], defaults[4], defaults[5], defaults[6], defaults[7]};
    float inLevel = 0.0f, outLevel = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
