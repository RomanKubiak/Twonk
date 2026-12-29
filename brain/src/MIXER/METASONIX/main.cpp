/// @file main.cpp
/// @brief metasonix: four of Metasonix's vacuum-tube units in one insert cell, a MODEL picking which
///        (scripture/brain/cells/metasonix.md):
///  - TX-1 Vacuum Tube Agonizer: LEVEL, GRIND, STRANGLE, POUND, SUCKBASS.
///  - TX-2 Butt Probe: LEVEL, REAM, SCREW, FIST.
///  - TM-1 Waveshaper / Ringmod: LEVEL, PULSE TUNE, BEAM SCREEN, CARRIER TUNE, CARRIER LEVEL, RANGE.
///  - TM-7 Scrotum Smasher: SCROTUM, MEGA SCROTUM, SCROTUM UP YA ASS, DOUBLE SCROTUM, SMASH.
/// Each is its whole circuit, tubes and all, solved sample by sample (Boards.hpp, Net.hpp) at twice
/// the core's rate; the tube models were fitted to their datasheets and the circuits checked
/// against ngspice (tools/metasonix).
///
/// Added for an insert: INPUT (the track's full scale is 1 V at the unit's input jack, times this),
/// OUTPUT, MIX, B+ (the supply, as a share of the unit's own: a sagging or a pushed one), the CV jack
/// (empty, a knob's volts, or the slot's sidechain at 10 V full scale), the TM-1's carrier from the
/// sidechain, and OUTPUTS (the unit's two jacks as left and right, or either alone on both).
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <memory>

#include "Boards.hpp"
#include "runtime/Cell.hpp"

namespace {

using ms::Model;

enum ParamId {
    pModel, pInput, pOutput, pMix, pBplus, pCvJack, pCv, pOutputs,
    pTx1Level, pGrind, pStrangle, pPound, pSuckbass,
    pTx2Level, pReam, pScrew, pFist,
    pTm1Level, pPulse, pBeam, pCarTune, pCarLevel, pRange, pCarrier,
    pScrotum, pMega, pUpYaAss, pDouble, pSmash,
    paramCount
};
enum MeterId { mIn, mOut, mGlow, mCarrier, mPulse, mVolts, mLeft, mRight, meterCount };
enum CvJack { cvEmpty, cvKnob, cvSidechain };
enum Outputs { bothJacks, leftJack, rightJack };

constexpr float defaults[paramCount] = {
    0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f,
    0.5f, 0.3f, 0.6f, 0.5f, 0.0f,
    0.5f, 0.5f, 0.5f, 0.5f,
    0.5f, 0.6f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f,
    0.5f, 0.5f, 0.5f, 0.0f, 0.0f,
};

/// @brief Each model's knobs and switches among the values, in Boards.cpp's order (-1: none).
struct Layout {
    int knob[6];
    int sw[3];
};
constexpr Layout layouts[ms::modelCount] = {
    {{pTx1Level, pGrind, pStrangle, pPound, -1, -1}, {pSuckbass, -1, -1}},
    {{pTx2Level, pReam, pScrew, pFist, -1, -1}, {-1, -1, -1}},
    {{pTm1Level, pPulse, pBeam, pCarTune, pCarLevel, -1}, {pRange, pCarrier, -1}},
    {{pScrotum, pMega, pUpYaAss, -1, -1, -1}, {pDouble, pSmash, -1}},
};
/// @brief Volts at the unit's jacks to the track's full scale: each one's output at its defaults
///        with the track at -12 dB comes out near -12 dB (test_metasonix).
constexpr double makeup[ms::modelCount] = {2.2, 3.0, 0.65, 0.105};

/// @brief The insert's own output stage: past full scale the swing (a howling TX-2 makes tens of volts)
///        rounds off at 1.5 times it.
double ceiling(double x) { return 1.5 * std::tanh(x / 1.5); }

double dbGain(float db) { return std::pow(10.0, static_cast<double>(db) / 20.0); }

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "metasonix");
    d.instances = 1;
    cell::setCategory(d, "distortion");
    cell::setAudio(d, 4, 2, 2, 1);   // 2-3: the sidechain, for the CV jack and the TM-1's carrier
    cell::addOption(d, "model", "MODEL", "METASONIX", {"TX-1", "TX-2", "TM-1", "TM-7"}, 0, cell::radio);
    cell::addParam(d, "input", "INPUT", "INSERT", -24.0f, 24.0f, defaults[pInput]);
    cell::addParam(d, "output", "OUTPUT", "INSERT", -24.0f, 24.0f, defaults[pOutput]);
    cell::addParam(d, "mix", "MIX", "INSERT", 0.0f, 1.0f, defaults[pMix]);
    cell::addParam(d, "bplus", "B+", "INSERT", 0.6f, 1.2f, defaults[pBplus]);
    cell::addOption(d, "cvjack", "CV JACK", "INSERT", {"EMPTY", "KNOB", "SIDECHAIN"}, 0, cell::radio);
    cell::addParam(d, "cv", "CV", "INSERT", -10.0f, 10.0f, defaults[pCv]);
    cell::addOption(d, "outputs", "OUTPUTS", "INSERT", {"BOTH JACKS", "LEFT JACK", "RIGHT JACK"}, 0, cell::radio);
    cell::addParam(d, "tx1level", "LEVEL", "TX-1", 0.0f, 1.0f, defaults[pTx1Level]);
    cell::addParam(d, "grind", "GRIND", "TX-1", 0.0f, 1.0f, defaults[pGrind]);
    cell::addParam(d, "strangle", "STRANGLE", "TX-1", 0.0f, 1.0f, defaults[pStrangle]);
    cell::addParam(d, "pound", "POUND", "TX-1", 0.0f, 1.0f, defaults[pPound]);
    cell::addOption(d, "suckbass", "SUCKBASS", "TX-1", {"OFF", "ON"}, 0, cell::toggle);
    cell::addParam(d, "tx2level", "LEVEL", "TX-2", 0.0f, 1.0f, defaults[pTx2Level]);
    cell::addParam(d, "ream", "REAM", "TX-2", 0.0f, 1.0f, defaults[pReam]);
    cell::addParam(d, "screw", "SCREW", "TX-2", 0.0f, 1.0f, defaults[pScrew]);
    cell::addParam(d, "fist", "FIST", "TX-2", 0.0f, 1.0f, defaults[pFist]);
    cell::addParam(d, "tm1level", "LEVEL", "TM-1", 0.0f, 1.0f, defaults[pTm1Level]);
    cell::addParam(d, "pulse", "PULSE TUNE", "TM-1", 0.0f, 1.0f, defaults[pPulse]);
    cell::addParam(d, "beam", "BEAM SCREEN", "TM-1", 0.0f, 1.0f, defaults[pBeam]);
    cell::addParam(d, "cartune", "CARRIER TUNE", "TM-1", 0.0f, 1.0f, defaults[pCarTune]);
    cell::addParam(d, "carlevel", "CARRIER LEVEL", "TM-1", 0.0f, 1.0f, defaults[pCarLevel]);
    cell::addOption(d, "range", "RANGE", "TM-1", {"HIGH", "LOW"}, 0, cell::toggle);
    cell::addOption(d, "carrier", "CARRIER", "TM-1", {"INTERNAL", "SIDECHAIN"}, 0, cell::radio);
    cell::addParam(d, "scrotum", "SCROTUM", "TM-7", 0.0f, 1.0f, defaults[pScrotum]);
    cell::addParam(d, "mega", "MEGA SCROTUM", "TM-7", 0.0f, 1.0f, defaults[pMega]);
    cell::addParam(d, "upyaass", "SCROTUM UP YA ASS", "TM-7", 0.0f, 1.0f, defaults[pUpYaAss]);
    cell::addOption(d, "double", "DOUBLE SCROTUM", "TM-7", {"OFF", "ON"}, 0, cell::toggle);
    cell::addOption(d, "smash", "SMASH", "TM-7", {"OFF", "ON"}, 0, cell::toggle);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "glow", cell::level);
    cell::addMeter(d, "carrier", cell::level);
    cell::addMeter(d, "pulse", cell::level);
    cell::addMeter(d, "volts", cell::level);
    cell::addMeter(d, "left", cell::level);
    cell::addMeter(d, "right", cell::level);
}

/// @brief 2x up and down: a 31-tap half-band FIR (a Blackman-windowed sinc at a quarter of the
///        doubled rate), the input zero-stuffed on the way up.
class Halfband {
public:
    Halfband()
    {
        constexpr int mid = taps / 2;
        double sum = 0.0;
        for (int n = 0; n < taps; ++n) {
            const double x = n - mid;
            const double sinc = n == mid ? 0.5 : std::sin(0.5 * M_PI * x) / (M_PI * x);
            const double w = 0.42 - 0.5 * std::cos(2.0 * M_PI * n / (taps - 1)) + 0.08 * std::cos(4.0 * M_PI * n / (taps - 1));
            h[static_cast<std::size_t>(n)] = sinc * w;
            sum += sinc * w;
        }
        for (double& c : h) c /= sum;
    }
    void clear()
    {
        line.fill(0.0);
        pos = 0;
    }
    /// @brief One input sample to two at twice the rate.
    void upsample(double x, double& even, double& odd)
    {
        push(x);
        even = 2.0 * filter();
        push(0.0);
        odd = 2.0 * filter();
    }
    /// @brief Two samples at twice the rate to one.
    double downsample(double a, double b)
    {
        push(a);
        push(b);
        return filter();
    }

private:
    static constexpr int taps = 31;
    void push(double x)
    {
        pos = (pos + taps - 1) % taps;
        line[static_cast<std::size_t>(pos)] = line[static_cast<std::size_t>(pos + taps)] = x;
    }
    double filter() const
    {
        double y = 0.0;
        for (int n = 0; n < taps; ++n) y += h[static_cast<std::size_t>(n)] * line[static_cast<std::size_t>(pos + n)];
        return y;
    }
    std::array<double, taps> h{};
    std::array<double, 2 * taps> line{};
    int pos = 0;
};

class Unit final : public cell::Processor {
public:
    Unit()
    {
        std::copy(std::begin(defaults), std::end(defaults), v);
        for (int m = 0; m < ms::modelCount; ++m) boards[m] = ms::makeBoard(static_cast<Model>(m));
    }
    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0;
        std::copy(std::begin(v), std::end(v), glided);
        // the solve's tolerance: a few mV on swings of tens of volts (tools/metasonix: the ngspice match
        // holds, at a fifth the Newton steps of 1e-6)
        for (auto& b : boards) {
            b->net.settled = 3e-3;
            b->apply(controls(static_cast<Model>(&b - boards)));
            b->prepare(2.0 * rate);
        }
        dcCoef = 1.0 - std::exp(-2.0 * M_PI * 8.0 / rate);   // the output's DC blocker: 8 Hz
        fadeStep = 1.0 / (0.015 * rate);
        reset();
    }
    void reset() override
    {
        for (Halfband& f : up) f.clear();
        for (Halfband& f : down) f.clear();
        dcL = dcR = 0.0;
        model = current();
        fade = 1.0;
        std::copy(std::begin(v), std::end(v), glided);
        applied = -1;
        for (auto& b : boards) b->settle();
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < paramCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        // a block far over its time said in the log, with what the solve did in it
        const auto t0 = std::chrono::steady_clock::now();
        ms::Net& n = boards[model]->net;
        const long long it0 = n.totalIterations, st0 = n.totalSteps, co0 = n.continued, re0 = n.resets;
        work(io);
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        spent += took;
        heard += io.frames;
        steps += n.totalSteps - st0, iters += n.totalIterations - it0, rescues += n.continued - co0, resets += n.resets - re0;
        if (heard >= 2.0 * rate) {   // the load over two seconds, in the log when it nears the whole of a core
            const double load = spent * rate / static_cast<double>(heard);
            if (load > 0.6)
                std::fprintf(stderr, "metasonix: model %d at %.0f %% of real time (blocks of %u): %.1f iterations a step, %lld rescues, %lld resets\n",
                             static_cast<int>(model), 100.0 * load, io.frames, static_cast<double>(iters) / static_cast<double>(std::max(1LL, steps)), rescues, resets);
            spent = 0.0, heard = 0, steps = iters = rescues = resets = 0;
        }
    }
    void work(const cell::Io& io)
    {
        // the knobs glide at the block's rate (a pot's travel, a route's steps), and the board is
        // told of them when they moved: a resistor that changed re-reduces its netlist
        const double glide = 1.0 - std::exp(-static_cast<double>(io.frames) / (0.020 * rate));
        bool moved = applied != static_cast<int>(model);
        for (int i = 0; i < paramCount; ++i) {
            const double was = glided[i];
            glided[i] += (v[i] - glided[i]) * glide;
            if (std::fabs(glided[i] - v[i]) < 1e-4) glided[i] = v[i];
            moved = moved || std::fabs(glided[i] - was) > 1e-6;
        }
        ms::Board& b = *boards[model];
        b.net.budget = 2 + static_cast<int>(io.frames / 64);   // rescues this block (see ms::Net::budget)
        if (moved) {
            b.apply(controls(model));
            applied = static_cast<int>(model);
        }
        const Model wanted = current();
        const double inGain = dbGain(v[pInput]), outGain = dbGain(v[pOutput]) * makeup[model];
        const int jack = std::clamp(static_cast<int>(std::lround(v[pCvJack])), 0, 2);
        const int outputs = std::clamp(static_cast<int>(std::lround(v[pOutputs])), 0, 2);
        const double mix = std::clamp(static_cast<double>(v[pMix]), 0.0, 1.0);
        double inPeak = 0.0, outPeak = 0.0, lPeak = 0.0, rPeak = 0.0;
        for (unsigned int i = 0; i < io.frames; ++i) {
            const double l = io.in[0][i], r = io.in[1][i];
            const double side = (io.in[2][i] + io.in[3][i]) * 0.5;
            const double x = (l + r) * 0.5 * inGain;
            inPeak = std::max(inPeak, std::fabs(x));
            double xs[2], ss[2];
            up[0].upsample(x, xs[0], xs[1]);
            up[1].upsample(side, ss[0], ss[1]);
            double jl[2], jr[2];
            for (int k = 0; k < 2; ++k) {
                ms::Drive d;
                d.in = xs[k];
                d.cv = jack == cvKnob ? glided[pCv] : jack == cvSidechain ? 10.0 * ss[k] : 0.0;
                d.carrier = 10.0 * ss[k];
                b.run(d, jl[k], jr[k]);
                if (!std::isfinite(jl[k]) || !std::isfinite(jr[k])) {   // the solve lost: the operating point again
                    if (b.net.budget > 0) b.net.budget -= 4, b.settle();
                    jl[k] = jr[k] = 0.0;
                }
            }
            double ol = down[0].downsample(jl[0], jl[1]);
            double orr = down[1].downsample(jr[0], jr[1]);
            lPeak = std::max(lPeak, std::fabs(ol));
            rPeak = std::max(rPeak, std::fabs(orr));
            if (outputs == leftJack) orr = ol;
            else if (outputs == rightJack) ol = orr;
            dcL += (ol - dcL) * dcCoef;
            dcR += (orr - dcR) * dcCoef;
            ol = ceiling((ol - dcL) * outGain) * fade;
            orr = ceiling((orr - dcR) * outGain) * fade;
            // a model changed: out, the other board in (its operating point again), back up
            if (wanted != model) {
                fade -= fadeStep;
                if (fade <= 0.0) {
                    fade = 0.0;
                    model = wanted;
                    applied = -1;
                    boards[model]->apply(controls(model));
                    boards[model]->settle();
                    dcL = dcR = 0.0;
                    for (Halfband& f : down) f.clear();
                    work(sliceOf(io, i + 1));
                    return;
                }
            } else {
                fade = std::min(1.0, fade + fadeStep);
            }
            const float outL = static_cast<float>(l + (ol - l) * mix);
            const float outR = static_cast<float>(r + (orr - r) * mix);
            io.out[0][i] = std::isfinite(outL) ? outL : 0.0f;
            io.out[1][i] = std::isfinite(outR) ? outR : 0.0f;
            outPeak = std::max(outPeak, static_cast<double>(std::max(std::fabs(io.out[0][i]), std::fabs(io.out[1][i]))));
        }
        meterIn = std::max(meterIn, static_cast<float>(inPeak));
        meterOut = std::max(meterOut, static_cast<float>(outPeak));
        meterL = std::max(meterL, static_cast<float>(lPeak));
        meterR = std::max(meterR, static_cast<float>(rPeak));
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        const ms::Board& b = *boards[model];
        m[mIn] = meterIn, m[mOut] = meterOut;
        m[mGlow] = static_cast<float>(b.glow());
        m[mCarrier] = static_cast<float>(b.carrierHz());
        m[mPulse] = static_cast<float>(b.pulseHz());
        m[mVolts] = 2.0f * std::max(meterL, meterR);   // the Ballantine: peak to peak, in volts at the jacks
        m[mLeft] = meterL, m[mRight] = meterR;
        meterIn = meterOut = meterL = meterR = 0.0f;
    }
    void paramText(int index, float value, char* text, std::size_t size) const override
    {
        switch (index) {
        case pInput:
        case pOutput: std::snprintf(text, size, "%+.1f dB", static_cast<double>(value)); return;
        case pMix: std::snprintf(text, size, "%.0f%%", static_cast<double>(value) * 100.0); return;
        case pBplus: {
            const int m = current();
            std::snprintf(text, size, "%.0f V", static_cast<double>(value) * boards[m]->supply());
            return;
        }
        case pCv: std::snprintf(text, size, "%+.2f V", static_cast<double>(value)); return;
        case pCarTune: {
            const double r = 1e3 + 100e3 * (1.0 - ms::audio(value));
            const double c = v[pRange] > 0.5f ? 5e-6 : 220e-9;
            const double hz = 1.0 / (2.0 * r * c * std::log(1.2));
            std::snprintf(text, size, hz >= 1000.0 ? "%.2f kHz" : "%.1f Hz", hz >= 1000.0 ? hz / 1000.0 : hz);
            return;
        }
        default: cell::Processor::paramText(index, value, text, size); return;
        }
    }

private:
    Model current() const { return static_cast<Model>(std::clamp(static_cast<int>(std::lround(v[pModel])), 0, ms::modelCount - 1)); }
    ms::Controls controls(Model m) const
    {
        ms::Controls c;
        const Layout& l = layouts[m];
        for (int k = 0; k < 6; ++k)
            if (l.knob[k] >= 0) c.knob[k] = glided[l.knob[k]];
        for (int k = 0; k < 3; ++k)
            if (l.sw[k] >= 0) c.sw[k] = v[l.sw[k]] > 0.5f ? 1 : 0;
        c.bplus = glided[pBplus];
        c.cvPatched = std::lround(v[pCvJack]) != cvEmpty;
        return c;
    }
    static cell::Io sliceOf(const cell::Io& io, unsigned int from)
    {
        cell::Io s = io;
        for (int c = 0; c < 4; ++c) s.in[c] = io.in[c] + from;
        for (int c = 0; c < 2; ++c) s.out[c] = io.out[c] + from;
        s.frames = io.frames - from;
        return s;
    }

    std::unique_ptr<ms::Board> boards[ms::modelCount];
    Halfband up[2], down[2];
    Model model = ms::tx1;
    int applied = -1;
    double spent = 0.0;   ///< the load's log (see process)
    long long heard = 0, steps = 0, iters = 0, rescues = 0, resets = 0;
    double rate = 48000.0, dcCoef = 0.0, dcL = 0.0, dcR = 0.0, fade = 1.0, fadeStep = 0.001;
    float v[paramCount] = {};
    double glided[paramCount] = {};
    float meterIn = 0.0f, meterOut = 0.0f, meterL = 0.0f, meterR = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
