/// @file main.cpp
/// @brief filter: the FILTER insert - five filter models behind one MODEL choice, with a feedback
///        loop round the filter (the output back to the input, its DC taken out so it cannot lock
///        up) and a dry/wet mix (scripture/brain/cells/filter.md).
///
/// - LADDER: JUCE 8's ladder filter (LadderFilter.hpp), as the LADDER insert ran it; its six modes.
/// - POLIVOKS: the Polivoks synthesizer's filter from its circuit, fitted to ngspice (Polivoks.hpp).
///   LP, BP, or the two mixed at equal power (the Eurorack version's MIX).
/// - SALLEN-KEY: va-filter's MS-20-like low pass (VaFilter.hpp, GPL-3.0).
/// - SVF: va-filter's Wasp-like multimode (LP, HP, BP, NOTCH, BP NORM).
/// - TB-303: the filter of the brain's 303s, Open303's (Acid.hpp).
///
/// The four after the ladder run at twice the rate, through va-filter's half-band filters, behind
/// its DC filter. This program is GPL-3.0 because va-filter is (VaFilter.cpp).
///
/// The values keep the LADDER's order, the new ones after them, so a session's values and the MOD
/// page's routes (by index) still land where they did. The core's modulation comes as one value a
/// block: CUTOFF and RESO glide (the ladder smooths them itself; the others over 20 ms here).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

#include "Acid.hpp"
#include "runtime/Cell.hpp"
#include "LadderFilter.hpp"
#include "Polivoks.hpp"
#include "VaFilter.hpp"

namespace {

enum Value { vMode, vCutoff, vReso, vDrive, vFeedback, vMix, vModel, vSvfMode, vPoliMode, vBlend, valueCount };
enum MeterId { mIn, mOut, meterCount };
enum Model { ladderModel, polivoksModel, sallenKeyModel, svfModel, tb303Model, modelCount };
constexpr float defaults[valueCount] = {1.0f, 0.75f, 0.2f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.5f};   // LP24 ladder
constexpr float pi = 3.14159265358979f;
constexpr float minCutoff = 20.0f;
constexpr float maxCutoff = 20000.0f;
constexpr float maxDrive = 10.0f;       ///< the ladder's drive at the top of its range (1 at the bottom)
constexpr float maxFeedback = 1.2f;     ///< output fed back to the input at the top of the range
constexpr float dcHz = 10.0f;           ///< corner of the DC blocker in the feedback loop
constexpr double poliLow = 5.2;         ///< the Polivoks' FRQ pot at its foot (ngspice: 35 Hz at 3 V, x6.7 a 3 V)
constexpr double poliHigh = 10400.0;    ///< ... and at its top (12 V)
constexpr double poliVolts = 5.0;       ///< a full-scale sample, in the circuit's volts, at DRIVE 0

float cutoffHz(float value) { return minCutoff * std::pow(maxCutoff / minCutoff, std::clamp(value, 0.0f, 1.0f)); }
int modelOf(float v) { return std::clamp(static_cast<int>(std::lround(v)), 0, modelCount - 1); }

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "filter");
    d.instances = 1;
    cell::setCategory(d, "filter");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addOption(d, "mode", "MODE", "FILTER", {"LP12", "LP24", "HP12", "HP24", "BP12", "BP24"}, 1, cell::combo);
    cell::addParam(d, "cutoff", "CUTOFF", "FILTER", 0.0f, 1.0f, defaults[vCutoff]);
    cell::addParam(d, "reso", "RESO", "FILTER", 0.0f, 1.0f, defaults[vReso]);
    cell::addParam(d, "drive", "DRIVE", "DRIVE", 0.0f, 1.0f, defaults[vDrive]);
    cell::addParam(d, "feedback", "FEEDBACK", "DRIVE", 0.0f, 1.0f, defaults[vFeedback]);
    cell::addParam(d, "mix", "MIX", "OUT", 0.0f, 1.0f, defaults[vMix]);
    cell::addOption(d, "model", "MODEL", "FILTER", {"LADDER", "POLIVOKS", "SALLEN-KEY", "SVF", "TB-303"}, 0, cell::radio);
    cell::addOption(d, "svfmode", "SVF MODE", "FILTER", {"LP", "HP", "BP", "NOTCH", "BP NORM"}, 0, cell::radio);
    cell::addOption(d, "polimode", "OUTPUT", "FILTER", {"LP", "BP", "MIX"}, 0, cell::radio);
    cell::addParam(d, "blend", "LP > BP", "FILTER", 0.0f, 1.0f, defaults[vBlend]);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

/// @brief One channel of the models that run oversampled.
struct Chain {
    explicit Chain(const va::Params& p) : sk(p), svf(p) {}
    va::DcFilter dc;
    va::Halfband up, down;
    va::SallenKey sk;
    va::Svf svf;
    polivoks::Filter poli;
    acid::Filter acid;
    float last = 0.0f, loopDc = 0.0f;   ///< the feedback loop's previous output, and its DC
    void reset()
    {
        dc = {};
        up.reset(), down.reset();
        sk.reset(), svf.reset(), poli.reset(), acid.reset();
        last = loopDc = 0.0f;
    }
};

class Unit final : public cell::Processor {
public:
    void prepare(float sampleRate) override
    {
        fs = sampleRate > 0.0f ? sampleRate : 48000.0f;
        filter.setSampleRate(fs);
        glide = 1.0f - std::exp(-1.0f / (0.020f * fs));
        hz = targetHz(), res = v[vReso];
        apply();
        reset();
    }
    void reset() override
    {
        filter.reset();   // a fresh start is at its settings, not on a ramp towards them
        last.fill(0.0f);
        dc.fill(0.0f);
        hz = targetHz(), res = v[vReso];
        updateModels();
        for (Chain& c : chains) c.reset();
        stereo = false;
    }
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
        const int m = modelOf(v[vModel]);
        if (m != model) {   // another model: from silence, as a changed ladder mode does
            model = m;
            reset();
        }
        const float dcCoef = 1.0f - std::exp(-2.0f * pi * dcHz / fs);
        if (model == ladderModel) {
            apply();
            // a mono signal (every drum synth voice, mono samples) needs the filter once, not twice
            const bool mono = last[0] == last[1] && dc[0] == dc[1] && std::equal(io.out[0], io.out[0] + io.frames, io.out[1]);
            filter.processBlock(io.out[0], io.out[1], io.frames, mono, v[vFeedback] * maxFeedback, v[vMix], dcCoef, last, dc);
        } else {
            processOversampled(io, dcCoef);
        }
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
        const int m = modelOf(v[vModel]);
        if (index == vCutoff) {
            double hzText = cutoffHz(value);
            if (m == polivoksModel) hzText = std::clamp(hzText, poliLow, poliHigh);
            if (m == tb303Model) hzText = std::clamp(hzText, acid::minHz, acid::maxHz);
            if (hzText >= 1000.0) std::snprintf(out, size, "%.1f kHz", hzText / 1000.0);
            else std::snprintf(out, size, hzText < 100.0 ? "%.1f Hz" : "%.0f Hz", hzText);
            return;
        }
        if (index == vDrive && m != ladderModel) {
            std::snprintf(out, size, "+%.1f dB", static_cast<double>(value) * (m == polivoksModel ? 20.0 : 24.0));
            return;
        }
        if (index == vBlend) {
            std::snprintf(out, size, "%.0f%% BP", static_cast<double>(value) * 100.0);
            return;
        }
        if (index == vReso || index == vDrive || index == vFeedback || index == vMix) {
            std::snprintf(out, size, "%.0f%%", static_cast<double>(value) * 100.0);
            return;
        }
        cell::Processor::paramText(index, value, out, size);
    }

private:
    void apply()
    {
        filter.setMode(std::clamp(static_cast<int>(std::lround(v[vMode])), 0, ladder::LadderFilter::modeCount - 1));
        filter.setCutoff(std::min(cutoffHz(v[vCutoff]), fs * 0.45f));
        filter.setResonance(v[vReso]);
        filter.setDrive(1.0f + v[vDrive] * (maxDrive - 1.0f));
    }
    double targetHz() const
    {
        const double h = cutoffHz(v[vCutoff]);
        const int m = modelOf(v[vModel]);
        return m == polivoksModel ? std::clamp(h, poliLow, poliHigh) : m == tb303Model ? std::clamp(h, acid::minHz, acid::maxHz) : h;
    }
    /// @brief The models' settings from the glided cutoff and resonance, at the oversampled rate.
    void updateModels()
    {
        const float rate2 = 2.0f * fs;
        params.update(static_cast<float>(std::min(hz, 0.45 * rate2)), std::clamp(res, 0.0f, 1.0f), rate2);
        params.drive = std::pow(15.849f, std::clamp(v[vDrive], 0.0f, 1.0f));   // va-filter's 0 .. 24 dB
        params.mode = std::clamp(static_cast<int>(std::lround(v[vSvfMode])), 0, 4);
        for (Chain& c : chains) {
            c.sk.update(), c.svf.update();
            c.poli.set(hz, res, rate2);
            c.acid.set(hz, res, rate2);
        }
    }
    float tick(Chain& c, float x)
    {
        switch (model) {
        case sallenKeyModel: return c.sk.tick(x);
        case tb303Model: return static_cast<float>(c.acid.tick(static_cast<double>(x * params.drive)));
        case svfModel: {
            // va-filter's circuit gives LP and BP at -6 dB and HP at -14 dB; made up, so that a change of
            // model or mode keeps the level (NOTCH and BP NORM are at 0 dB already)
            static constexpr float makeup[5] = {2.0f, 5.0f, 2.0f, 1.0f, 1.0f};
            return c.svf.tick(x) * makeup[params.mode];
        }
        default: {
            const double gain = std::pow(10.0, std::clamp(static_cast<double>(v[vDrive]), 0.0, 1.0));   // 0 .. 20 dB into the circuit
            double lp, bp;
            c.poli.tick(x * poliVolts * gain, lp, bp);
            const double scale = 1.0 / (poliVolts * std::sqrt(gain));   // back to unity at the lowest drive, half the drive at the top
            const int out = std::clamp(static_cast<int>(std::lround(v[vPoliMode])), 0, 2);
            const double a = std::clamp(static_cast<double>(v[vBlend]), 0.0, 1.0) * M_PI * 0.5;
            const double y = out == 0 ? -lp : out == 1 ? -bp : -lp * std::cos(a) - bp * std::sin(a);
            return static_cast<float>(y * scale);
        }
        }
    }
    void processOversampled(const cell::Io& io, float dcCoef)
    {
        const float fb = v[vFeedback] * maxFeedback, wet = std::clamp(v[vMix], 0.0f, 1.0f);
        const bool mono = std::equal(io.out[0], io.out[0] + io.frames, io.out[1]);
        if (!mono && !stereo) chains[1] = chains[0];   // the second channel picks up where the first is
        stereo = !mono;
        const double hzTo = targetHz();
        for (unsigned int i = 0; i < io.frames; ++i) {
            if ((i & 7) == 0) {   // the glide, its settings every eighth frame
                const double was = hz;
                const float resWas = res;
                for (int k = 0; k < 8; ++k) {
                    hz = std::exp(std::log(hz) + (std::log(hzTo) - std::log(hz)) * glide);
                    res += (v[vReso] - res) * glide;
                }
                if (std::fabs(hz - was) > 1e-6 * hz || std::fabs(res - resWas) > 1e-7f || i == 0) updateModels();
            }
            for (int ch = 0; ch < (mono ? 1 : 2); ++ch) {
                Chain& c = chains[static_cast<std::size_t>(ch)];
                const float dry = io.out[ch][i];
                c.loopDc += (c.last - c.loopDc) * dcCoef;
                const float x = c.dc.process(dry + fb * (c.last - c.loopDc));
                float y = 0.0f;
                for (int k = 0; k < 2; ++k) y = c.down.process(tick(c, c.up.process(k == 0 ? 2.0f * x : 0.0f)));
                if (!std::isfinite(y)) {
                    c.reset();
                    y = 0.0f;
                }
                c.last = y;
                io.out[ch][i] = dry + (y - dry) * wet;
            }
            if (mono) io.out[1][i] = io.out[0][i];
        }
    }

    ladder::LadderFilter filter;
    std::array<float, 2> last{}, dc{};   // the ladder's feedback loop: its previous output, and its DC
    va::Params params;
    std::array<Chain, 2> chains{Chain(params), Chain(params)};
    float fs = 48000.0f, glide = 0.0f, res = 0.2f;
    double hz = 1000.0;
    int model = ladderModel;
    bool stereo = false;
    float v[valueCount] = {defaults[0], defaults[1], defaults[2], defaults[3], defaults[4], defaults[5], defaults[6], defaults[7], defaults[8], defaults[9]};
    float inLevel = 0.0f, outLevel = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
