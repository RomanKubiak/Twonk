/// @file main.cpp
/// @brief stardust_lpd: the Stardust mastering effect as a cell - one stardust::Core
///        (StardustCore.h, koswir's emulation of Arguru's Stardust 1.5.1, MIT) for one insert slot.
///
/// The parameters carry the ids the core's panel binds by ("bass.freq", ...). A
/// rotator is an option (OFF, 2/4/8 POLE) and reaches the emulation as index / 3, which its
/// thresholds (0.25, 0.5, 0.75) read back as the same choice; every other value is the knob's
/// 0..1, as the original's. The texts are the original's (formatValue in koswir's MPC version).
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "StardustCore.h"

namespace {

namespace sd = stardust;

struct Entry {
    const char* id;
    const char* label;
    const char* group;
    int core;      ///< sd::Param
    bool rotator;
};

// The order of the panel (panel.json); the core binds by id anyway.
constexpr Entry table[] = {
    {"bass.phase", "PHASE ROT", "BASS ENHANCER", sd::BassRot, true},
    {"bass.freq", "FREQ", "BASS ENHANCER", sd::BassFreq, false},
    {"bass.q", "Q", "BASS ENHANCER", sd::BassQ, false},
    {"bass.gain", "GAIN", "BASS ENHANCER", sd::BassGain, false},
    {"stereo.wide", "WIDE", "STEREO ENHANCER", sd::Wide, false},
    {"stereo.delay", "DELAY", "STEREO ENHANCER", sd::Delay, false},
    {"mb.input", "INPUT", "MULTIBAND COMPRESSOR", sd::MbIn, false},
    {"mb.thresh", "THRESH", "MULTIBAND COMPRESSOR", sd::MbThr, false},
    {"mb.ratio", "RATIO", "MULTIBAND COMPRESSOR", sd::MbRatio, false},
    {"mb.attack", "ATTACK", "MULTIBAND COMPRESSOR", sd::MbAtk, false},
    {"mb.release", "RELEASE", "MULTIBAND COMPRESSOR", sd::MbRel, false},
    {"mb.output", "OUTPUT", "MULTIBAND COMPRESSOR", sd::MbOut, false},
    {"wb.input", "INPUT", "WIDEBAND COMPRESSOR", sd::WbIn, false},
    {"wb.thresh", "THRESH", "WIDEBAND COMPRESSOR", sd::WbThr, false},
    {"wb.ratio", "RATIO", "WIDEBAND COMPRESSOR", sd::WbRatio, false},
    {"wb.attack", "ATTACK", "WIDEBAND COMPRESSOR", sd::WbAtk, false},
    {"wb.release", "RELEASE", "WIDEBAND COMPRESSOR", sd::WbRel, false},
    {"wb.output", "OUTPUT", "WIDEBAND COMPRESSOR", sd::WbOut, false},
    {"treble.phase", "PHASE ROT", "TREBLE ENHANCER", sd::TrebRot, true},
    {"treble.freq", "FREQ", "TREBLE ENHANCER", sd::TrebFreq, false},
    {"treble.q", "Q", "TREBLE ENHANCER", sd::TrebQ, false},
    {"treble.gain", "GAIN", "TREBLE ENHANCER", sd::TrebGain, false},
};
constexpr int paramCount = static_cast<int>(sizeof table / sizeof table[0]);
static_assert(paramCount == sd::kParams, "every parameter of the emulation, once");

// in.l, in.r, the 8 bands' gain reduction, the wideband's, out.l, out.r
constexpr int meterCount = 13;

int pole(float v) { return v < .25f ? 0 : v < .5f ? 1 : v < .75f ? 2 : 3; }

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "stardust_lpd");
    d.instances = 1;
    cell::setCategory(d, "mastering");
    cell::setAudio(d, 2, 2, 1, 1);
    float house[sd::kParams];
    sd::Core::pumpingHouse(house);   // the original's default program
    for (const Entry& e : table) {
        if (e.rotator)
            cell::addOption(d, e.id, e.label, e.group, {"OFF", "2 POLE", "4 POLE", "8 POLE"}, pole(house[e.core]), cell::radio);
        else
            cell::addParam(d, e.id, e.label, e.group, 0.0f, 1.0f, house[e.core]);
    }
    cell::addMeter(d, "in.l", cell::level);
    cell::addMeter(d, "in.r", cell::level);
    const char* bands[] = {"gr.1", "gr.2", "gr.3", "gr.4", "gr.5", "gr.6", "gr.7", "gr.8"};
    for (const char* b : bands) cell::addMeter(d, b, cell::gain);
    cell::addMeter(d, "gr.wide", cell::gain);
    cell::addMeter(d, "out.l", cell::level);
    cell::addMeter(d, "out.r", cell::level);
}

class Unit final : public cell::Processor {
public:
    void prepare(float sampleRate) override
    {
        core.prepare(sampleRate);
        prepared = true;
    }
    void reset() override { core.reset(); }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < paramCount; ++i) {
            const Entry& e = table[i];
            core.p[e.core] = e.rotator ? values[i] / 3.0f : values[i];
        }
        if (prepared)
            core.update();
    }
    void process(const cell::Io& io) override
    {
        for (unsigned int i = 0; i < io.frames; ++i) core.tick(io.in[0][i], io.in[1][i], io.out[0][i], io.out[1][i]);
    }
    void readMeters(float* v, int count) override
    {
        if (count < meterCount)
            return;
        v[0] = core.inPeak[0];
        v[1] = core.inPeak[1];
        for (int b = 0; b < sd::kBands; ++b) v[2 + b] = core.bandMin[b];
        v[10] = core.wideMin;
        v[11] = core.outPeak[0];
        v[12] = core.outPeak[1];
        core.clearMeters();
    }
    void paramText(int index, float v, char* out, std::size_t size) const override
    {
        if (index < 0 || index >= paramCount)
            return;
        const Entry& e = table[index];
        if (e.rotator) {
            static const char* names[] = {"OFF", "2 POLE", "4 POLE", "8 POLE"};
            std::snprintf(out, size, "%s", names[pole(v / 3.0f)]);
            return;
        }
        switch (e.core) {
        case sd::BassFreq: std::snprintf(out, size, "%.0f Hz", static_cast<double>(sd::bassHz(v))); return;
        case sd::TrebFreq: std::snprintf(out, size, "%.2f kHz", static_cast<double>(sd::trebHz(v)) * .001); return;
        case sd::BassQ:
        case sd::TrebQ: std::snprintf(out, size, "%.2f", static_cast<double>(sd::eqQ(v))); return;
        case sd::BassGain:
        case sd::TrebGain: std::snprintf(out, size, "%.2f dB", static_cast<double>(sd::eqDb(v))); return;
        case sd::Wide: std::snprintf(out, size, "%.2f", static_cast<double>(v)); return;
        case sd::Delay: std::snprintf(out, size, "%.2f ms", static_cast<double>(sd::delayMs(v))); return;
        case sd::MbThr:
        case sd::WbThr: std::snprintf(out, size, "%.2f dB", 20.0 * std::log10(static_cast<double>(sd::threshLin(v)))); return;
        case sd::MbRatio:
        case sd::WbRatio:
            if (v >= 1.0f)
                std::snprintf(out, size, "LIMITER");
            else
                std::snprintf(out, size, "%.2f:1", 1.0 / (1.0 - static_cast<double>(v)));
            return;
        case sd::MbAtk:
        case sd::WbAtk: std::snprintf(out, size, "%.2f ms", static_cast<double>(sd::attackMs(v))); return;
        case sd::MbRel:
        case sd::WbRel: {
            const double ms = static_cast<double>(sd::releaseMs(v));
            if (ms >= 1000.0)
                std::snprintf(out, size, "%.2f s", ms / 1000.0);
            else
                std::snprintf(out, size, "%.0f ms", ms);
            return;
        }
        default: std::snprintf(out, size, "%+.2f dB", 20.0 * std::log10(static_cast<double>(sd::gainLin(v)))); return;
        }
    }

private:
    sd::Core core;
    bool prepared = false;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, cell::Spec{describe, make}); }
