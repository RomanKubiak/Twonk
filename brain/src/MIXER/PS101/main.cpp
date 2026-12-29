/// @file main.cpp
/// @brief ps101: the Eventide Clockworks Instant Phaser PS 101 as an insert cell, from its manual and its
///        schematic (food/PS101-Instant-Phaser.pdf, food/Eventide PS-101.pdf; scripture/brain/cells/ps101.md).
///
/// The unit: eight identical first-order all-pass sections in series, each a 741 around a JFET that is its
/// resistor to ground with a 0.22 uF capacitor (so up to 1440 degrees: four notches), the JFETs' gates
/// tied together on one control voltage. DEPTH brings the direct signal in beside the phased one: none
/// fully counter-clockwise (the phased signal alone, flat but moving: the Doppler effect), both equal
/// fully clockwise (the deepest notches). The control voltage comes, as FUNCTION says, from the dPhi knob
/// (MANUAL), a triangle oscillator of 0.1 to 10 Hz, an envelope follower (a germanium diode into 6.8 uF:
/// a fast attack, RELEASE 0.1 to 5 s, clamped by a 4.3 V zener; THRESHOLD is its gain) or the REMOTE
/// jack, here a value the MOD page's routes move. Two outputs: MAIN after the eighth section, AUX after
/// the fourth (where the schematic leaves it open; see the doc). IN/OUT bypasses it, as the key does.
///
/// Added for an insert: OUTPUTS (the unit's MAIN and AUX from the two inputs summed, or two units
/// interlocked, one per side), and ENV FROM (the follower on the input or on the slot's sidechain).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <memory>

#include "runtime/Cell.hpp"

namespace {

enum ParamId { pInOut, pDepth, pOsc, pPhase, pThreshold, pRelease, pFunction, pPower, pRemote, pOutputs, pEnvFrom, paramCount };
enum MeterId { mIn, mOut, mControl, mLamp, mHertz, mEnv, meterCount };
enum Function { manual, oscillator, envelope, remote };

constexpr int sections = 8;
constexpr int auxTap = 4;                 ///< AUX: after this many sections
constexpr double floorHz = 15.4;          ///< the JFET pinched off: 47K with 0.22 uF
constexpr double topHz = 6000.0;          ///< the JFET fully on
constexpr double dryMatch = 0.9;          ///< DEPTH clockwise: the direct signal as the network's own, to the -20 dB the spec gives
constexpr double fullScale = 0.35;        ///< THRESHOLD clockwise: the follower driven past the zener by -9 dB, so that
                                          ///< peaks of -6 dB hold it at full phasing (the spec)
constexpr double diodeDrop = 0.06;        ///< the 1N277's knee, of the 4.3 V the zener lets through
constexpr double attackSeconds = 0.005;   ///< the diode into 6.8 uF from the op amp

double oscHz(double v) { return 0.1 * std::pow(100.0, std::clamp(v, 0.0, 1.0)); }
double releaseSeconds(double v) { return 0.1 * std::pow(50.0, std::clamp(v, 0.0, 1.0)); }
double thresholdGain(double v) { return std::pow(10.0, -2.0 * (1.0 - std::clamp(v, 0.0, 1.0))) / fullScale; }   // a 40 dB taper
/// @brief The sections' corner for a control voltage 0..1: the JFET's conductance on top of the 47K, square in it.
double cornerHz(double cv) { cv = std::clamp(cv, 0.0, 1.0); return floorHz + (topHz - floorHz) * cv * cv; }

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "ps101");
    d.instances = 1;
    cell::setCategory(d, "modulation");
    cell::setAudio(d, 4, 2, 2, 1);   // 2-3: the sidechain, for ENV FROM
    cell::addOption(d, "inout", "IN / OUT", "PHASER", {"OUT", "IN"}, 1, cell::toggle);
    cell::addParam(d, "depth", "DEPTH", "PHASER", 0.0f, 1.0f, 1.0f);
    cell::addParam(d, "osc", "OSCILLATOR", "CONTROL", 0.0f, 1.0f, 0.35f);
    cell::addParam(d, "phase", "MANUAL", "CONTROL", 0.0f, 1.0f, 0.5f);
    cell::addParam(d, "threshold", "THRESHOLD", "ENVELOPE FOLLOWER", 0.0f, 1.0f, 0.6f);
    cell::addParam(d, "release", "RELEASE", "ENVELOPE FOLLOWER", 0.0f, 1.0f, 0.83f);
    cell::addOption(d, "function", "FUNCTION", "CONTROL", {"MANUAL", "OSCILLATOR", "ENVELOPE", "REMOTE"}, 1, cell::radio);
    cell::addOption(d, "power", "POWER", "PHASER", {"OFF", "ON"}, 1, cell::toggle);
    cell::addParam(d, "remote", "REMOTE", "CONTROL", 0.0f, 1.0f, 0.0f);
    cell::addOption(d, "outputs", "OUTPUTS", "REAR", {"MAIN + AUX", "TWO UNITS"}, 0, cell::radio);
    cell::addOption(d, "envfrom", "ENV FROM", "REAR", {"INPUT", "SIDECHAIN"}, 0, cell::radio);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "control", cell::level);
    cell::addMeter(d, "lamp", cell::level);
    cell::addMeter(d, "hertz", cell::level);
    cell::addMeter(d, "env", cell::level);
}

/// @brief One network of eight sections, tapped after the fourth and the eighth.
struct Network {
    double s[sections] = {};
    void clear() { std::fill(std::begin(s), std::end(s), 0.0); }
    /// @return the eighth section's output; @p aux gets the fourth's
    double run(double x, double a, double& aux)
    {
        for (int i = 0; i < sections; ++i) {
            const double y = a * x + s[i];   // (a + z^-1) / (1 + a z^-1): 1 at DC, -1 at Nyquist
            s[i] = x - a * y;
            x = y;
            if (i == auxTap - 1) aux = x;
        }
        return x;
    }
};

class Unit final : public cell::Processor {
public:
    Unit()
    {
        const float defaults[paramCount] = {1.0f, 1.0f, 0.35f, 0.5f, 0.6f, 0.83f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f};
        std::copy(std::begin(defaults), std::end(defaults), v);
    }
    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0;
        knobGlide = 1.0 - std::exp(-1.0 / (0.010 * rate));     // a pot, or a block's mod, followed in 10 ms
        lampGlide = 1.0 - std::exp(-1.0 / (0.060 * rate));     // the lamp's filament
        attack = 1.0 - std::exp(-1.0 / (attackSeconds * rate));
        switchStep = 1.0 / (0.010 * rate);                    // the key and the power: a 10 ms fade, no click
        reset();
    }
    void reset() override
    {
        net[0].clear(), net[1].clear();
        env = 0.0, lamp = 0.0, phase = 0.25;
        manualCv = v[pPhase], remoteCv = v[pRemote], depth = v[pDepth];
        wet = v[pInOut] > 0.5f && v[pPower] > 0.5f ? 1.0 : 0.0;
        cv = sourceCv();
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < paramCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        const bool on = v[pPower] > 0.5f;
        const double wetTo = on && v[pInOut] > 0.5f ? 1.0 : 0.0;
        const int function = std::clamp(static_cast<int>(std::lround(v[pFunction])), 0, 3);
        const bool twoUnits = v[pOutputs] > 0.5f;
        const bool fromSidechain = v[pEnvFrom] > 0.5f;   // in[2], in[3]: the sidechain, silent when it is OFF
        const double step = oscHz(v[pOsc]) / rate * 2.0;   // the triangle's travel per frame, 0..1..0 in a period
        const double fall = std::exp(-1.0 / (releaseSeconds(v[pRelease]) * rate));
        const double gain = thresholdGain(v[pThreshold]);
        double inPeak = 0.0, outPeak = 0.0;
        for (unsigned int i = 0; i < io.frames; ++i) {
            const double l = io.in[0][i], r = io.in[1][i];
            inPeak = std::max(inPeak, std::max(std::fabs(l), std::fabs(r)));
            // the oscillator runs while the unit is on, whatever FUNCTION says
            if (on) {
                phase += step;
                if (phase >= 2.0) phase -= 2.0;
            }
            // the follower: the inverted input's positive half, through the diode, into the capacitor
            const double heard = fromSidechain ? -(io.in[2][i] + io.in[3][i]) * 0.5 : -(l + r) * 0.5;
            const double drive = std::max(0.0, heard * gain - diodeDrop) / (1.0 - diodeDrop);
            env = std::min(1.0, drive > env ? env + (drive - env) * attack : env * fall);   // the zener: no further than full
            manualCv += (v[pPhase] - manualCv) * knobGlide;
            remoteCv += (v[pRemote] - remoteCv) * knobGlide;
            depth += (v[pDepth] - depth) * knobGlide;
            wet = wetTo > wet ? std::min(wetTo, wet + switchStep) : std::max(wetTo, wet - switchStep);
            const double to = !on ? 0.0 : function == manual ? manualCv : function == oscillator ? triangle() : function == envelope ? env : remoteCv;
            cv += (to - cv) * (function == oscillator ? 1.0 : knobGlide);
            lamp += ((on ? cv : 0.0) - lamp) * lampGlide;

            const double t = std::tan(M_PI * std::min(cornerHz(cv), 0.45 * rate) / rate);
            const double a = (t - 1.0) / (t + 1.0);
            const double dry = depth * dryMatch;
            double outL, outR;
            if (twoUnits) {
                double aux = 0.0;
                outL = dry * l + net[0].run(l, a, aux);
                outR = dry * r + net[1].run(r, a, aux);
            } else {
                const double x = (l + r) * 0.5;
                double aux = 0.0;
                outL = dry * x + net[0].run(x, a, aux);
                outR = dry * x + aux;
            }
            if (!std::isfinite(outL) || !std::isfinite(outR)) {   // a NaN in: the networks are cleared
                net[0].clear(), net[1].clear();
                outL = outR = 0.0;
            }
            io.out[0][i] = static_cast<float>(l + (outL - l) * wet);
            io.out[1][i] = static_cast<float>(r + (outR - r) * wet);
            outPeak = std::max(outPeak, static_cast<double>(std::max(std::fabs(io.out[0][i]), std::fabs(io.out[1][i]))));
        }
        meterIn = std::max(meterIn, static_cast<float>(inPeak));
        meterOut = std::max(meterOut, static_cast<float>(outPeak));
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mIn] = meterIn, m[mOut] = meterOut;
        m[mControl] = static_cast<float>(cv), m[mLamp] = static_cast<float>(lamp);
        m[mHertz] = static_cast<float>(cornerHz(cv)), m[mEnv] = static_cast<float>(env);
        meterIn = meterOut = 0.0f;
    }
    void paramText(int index, float value, char* text, std::size_t size) const override
    {
        switch (index) {
        case pDepth: std::snprintf(text, size, value < 0.005f ? "PHASED ONLY" : "%.0f%%", static_cast<double>(value) * 100.0); return;
        case pOsc: std::snprintf(text, size, "%.2f Hz", oscHz(value)); return;
        case pPhase:
        case pRemote: {
            const double hz = cornerHz(value) * std::tan(M_PI / 16.0);   // the first notch: 180 degrees over eight sections
            std::snprintf(text, size, hz >= 1000.0 ? "NOTCH %.2f kHz" : "NOTCH %.0f Hz", hz >= 1000.0 ? hz / 1000.0 : hz);
            return;
        }
        case pThreshold: std::snprintf(text, size, "FULL AT %+.0f dB", 20.0 * std::log10(1.0 / thresholdGain(value))); return;
        case pRelease: std::snprintf(text, size, "%.2f s", releaseSeconds(value)); return;
        default: cell::Processor::paramText(index, value, text, size); return;
        }
    }

private:
    double triangle() const { return phase < 1.0 ? phase : 2.0 - phase; }
    double sourceCv() const
    {
        const int function = std::clamp(static_cast<int>(std::lround(v[pFunction])), 0, 3);
        return function == manual ? manualCv : function == oscillator ? triangle() : function == envelope ? env : remoteCv;
    }

    Network net[2];
    double rate = 48000.0, knobGlide = 0.0, lampGlide = 0.0, attack = 0.0, switchStep = 0.0;
    double env = 0.0, lamp = 0.0, phase = 0.25, cv = 0.0, manualCv = 0.5, remoteCv = 0.0, depth = 1.0, wet = 1.0;
    float v[paramCount] = {};
    float meterIn = 0.0f, meterOut = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
