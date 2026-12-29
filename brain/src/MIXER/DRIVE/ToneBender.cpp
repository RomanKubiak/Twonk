#include "ToneBender.hpp"

#include <algorithm>
#include <cmath>

/// @file ToneBender.cpp
/// @brief The Tone Bender fuzz, sample by sample.

namespace {
constexpr float twoPi = 6.28318530718f;

float onePole(float hz, float fs) { return 1.0f - std::exp(-twoPi * std::min(hz, fs * 0.45f) / fs); }

/// @brief A germanium junction's soft knee: the positive half rounds early and gently, the
///        negative half later and harder - the lopsided clipping that gives the even harmonics.
float germanium(float v)
{
    return v >= 0.0f ? (1.0f - std::exp(-v)) : -(1.0f - std::exp(1.6f * v)) * 0.72f;
}
}  // namespace

float ToneBender::loCutHz(float v) { return 20.0f * std::pow(40.0f, std::clamp(v, 0.0f, 1.0f)); }
float ToneBender::hiCutHz(float v) { return 20000.0f * std::pow(0.05f, std::clamp(v, 0.0f, 1.0f)); }
float ToneBender::gateDb(float v) { return -80.0f + 60.0f * std::clamp(v, 0.0f, 1.0f); }

void ToneBender::init(float sampleRate)
{
    fs = sampleRate > 0.0f ? sampleRate : 48000.0f;
    lo = input = mid = lp = hc1 = hc2 = env = dcIn = dcOut = 0.0f;
    gateGain = 1.0f;
    inA = onePole(110.0f, fs);    // the MkII's small input capacitor into Q1: thin below ~110 Hz
    midA = onePole(25.0f, fs);    // the coupling between Q1 and Q2
    lpA = onePole(6500.0f, fs);   // the transistors' own roll-off and the output network
    gateAtt = 1.0f - std::exp(-1.0f / (0.0005f * fs));
    gateRel = 1.0f - std::exp(-1.0f / (0.08f * fs));
    gainAtt = 1.0f - std::exp(-1.0f / (0.001f * fs));
    gainRel = 1.0f - std::exp(-1.0f / (0.04f * fs));
}

void ToneBender::set(float attack, float b, float level, float gate, float loCut, float hiCut)
{
    attack = std::clamp(attack, 0.0f, 1.0f);
    b = std::clamp(b, 0.0f, 1.0f);
    // ATTACK: Q2/Q3's drive, a little to a great deal (an audio-taper pot)
    gain2 = 2.0f + 400.0f * attack * attack;
    // the bias: off centre as built (0.5); starved, a dead zone opens round zero (the sputter)
    bias = 0.12f + (b - 0.5f) * 0.4f;
    deadZone = b < 0.4f ? (0.4f - b) * 0.9f : 0.0f;
    out = 1.6f * std::clamp(level, 0.0f, 1.0f);
    loA = onePole(loCutHz(loCut), fs);
    hiCutOn = hiCut > 0.001f;
    const float g = std::tan(3.14159265f * std::min(hiCutHz(hiCut), fs * 0.45f) / fs);
    hcG = g / (1.0f + g);
    gateOn = gate > 0.001f;
    thresh = std::pow(10.0f, gateDb(gate) / 20.0f);
}

float ToneBender::pre(float x)
{
    // the gate's key: the input, before anything raises it
    const float a = std::fabs(x);
    env += (a - env) * (a > env ? gateAtt : gateRel);
    lo += loA * (x - lo);
    return x - lo;
}

float ToneBender::post(float v)
{
    if (hiCutOn) {   // HI CUT: two TPT poles
        const float v1 = (v - hc1) * hcG;
        const float y1 = v1 + hc1;
        hc1 = y1 + v1;
        const float v2 = (y1 - hc2) * hcG;
        const float y2 = v2 + hc2;
        hc2 = y2 + v2;
        v = y2;
    }
    if (gateOn) {   // GATE: under the threshold it closes as the cube of how far under
        const float r = thresh > 0.0f ? env / thresh : 1.0f;
        const float want = r >= 1.0f ? 1.0f : r * r * r;
        gateGain += (want - gateGain) * (want > gateGain ? gainAtt : gainRel);
        v *= gateGain;
    }
    return v;
}

float ToneBender::process(float x)
{
    // LO CUT (and the gate's key), then the pedal's own input at a hot pickup's level
    float v = pre(x) * 0.3f;
    input += inA * (v - input);
    v = v - input;

    // Q1: a mild stage, then the coupling into Q2
    v = germanium(v * 4.0f);
    mid += midA * (v - mid);
    v = v - mid;

    // Q2 / Q3: ATTACK's gain into the lopsided germanium knee, round the bias; starved, the
    // quiet part of the wave falls into the dead zone and breaks up
    float d = v * gain2;
    if (deadZone > 0.0f) d = d > deadZone ? d - deadZone : (d < -deadZone ? d + deadZone : 0.0f);
    v = germanium(d + bias) - germanium(bias);
    v = std::tanh(v * 1.5f);

    // the transistors' roll-off, then HI CUT and GATE
    lp += lpA * (v - lp);
    v = post(lp);

    // LEVEL, out through the coupling capacitor
    const float o = v * out;
    const float y = o - dcIn + 0.9995f * dcOut;
    dcIn = o;
    dcOut = y;
    return y;
}
