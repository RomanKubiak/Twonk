#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "ProOneBoard.hpp"

/// @file ProOneCircuit.hpp
/// @brief The parts of the Pro-One's board as numbers and small functions: what p1::Board is computed from, and the
///        PRO-600 cell's six voices of the same circuit (src/POLY/PRO600). Part numbers are the schematics' (SD112, SD121).

namespace p1::circuit {

constexpr float pi = 3.14159265358979f;   ///< (single precision)
constexpr float vt = 0.02585f;             ///< kT/q at 300 K.
constexpr float rail = 13.5f;              ///< Where an op amp on +/-15 V stops.

// --- the oscillators (CEM 3340, para. 2-2) ---
constexpr float sawVolts = 10.0f;          ///< Pin 8: 0 .. 2/3 of the supply.
constexpr float triVolts = 5.0f;           ///< Pin 10: 0 .. 1/3 of the supply.
constexpr float pulseVolts = 13.0f;        ///< Pin 4 into its pull-down (OSC B and the LFO: R199, R1103 to ground).
/// OSC A's pulse, high and low (volts), pulled to -15 V through R177: as SD112 marks it.
constexpr float aPulseHigh = 4.0f, aPulseLow = -8.0f;
constexpr float tuneVolts = 3.0f + 10.0f / 12.0f;       ///< The summing node at A-440: key A2 (2.833 V) with OCTAVE 1 (para. 5-2, step 32).
constexpr float lfoTop = 30.0f;            ///< The LFO at 10, Hz.
constexpr float lfoSquare = 0.486f;        ///< R1108/R1107 at the LFO's PW pin: 2.43 V of 5.

// --- the filter (CEM 3320, para. 2-5 and its data sheet) ---
constexpr float poleHz = 10490.0f;         ///< AIO / (2 pi REQ Cp): 0.9, 100K with the cell's 1M across it, 150 pF; at pin 12 = 0 V.
constexpr float octaveVolts = vt * 0.693147f;   ///< Pin 12: 18 mV an octave, a positive voltage lowering it.
constexpr float cellLimit = 5.73f;         ///< IREF (63 uA) in REQ: all the current a cell's input diode can lose.
constexpr float cellSwing = 6.0f;          ///< A buffer's swing about its 6.9 V: 12 V p-p.
constexpr float stageOhms = 91000.0f;      ///< REQ: what an input resistor is measured against.
constexpr float bufferGain = 3.4f;         ///< U110: 1 + R1144/R1146.
constexpr float qDivider = 1.636f / (51.0f + 1.636f);   ///< R1162 into R1163 and the resonance input's own 3.6K.
constexpr float qSlope = bufferGain * qDivider / (2.0f * vt);   ///< The resonance pair's tanh, per volt at the filter's output.
constexpr float cellHiss = 2.0e-4f;        ///< Volts of noise at the first cell, peak to peak: about -86 dB under a full oscillator.
constexpr float singsAt = 0.55f;           ///< RESONANCE where oscillation starts (para. 1-7, step 5).

// --- the final VCA (CA3280, para. 2-6) ---
constexpr float vcaLinearVolts = 0.5f * (15.0f - 0.6f) / 68000.0f * 40500.0f;   ///< Half of Id (R1141) through R1142 + R1140 and the diodes: 4.29 V.

// --- the envelopes (CEM 3310, para. 2-7) ---
constexpr float envTau = 24000.0f * 0.039e-6f;   ///< Rx Cx: R1197/R1201, C156/C161.
/// Volts: where the attack turns into the decay, and where it aims.
constexpr float envPeak = 5.0f, envAim = 6.5f;
constexpr float attackVolts = 5.0f * 100.0f / 1900.0f;   ///< A pot's end through 1.8M from -5 V (R1196, R1200, R1206, R1208).
constexpr float decayVolts = 5.0f * 100.0f / 2100.0f;    ///< ... through 2.0M (R1198, R1207).

// --- glide (para. 2-13) ---
constexpr float glideFarads = 0.01e-6f;    ///< C141.
constexpr float glideSource = (15.0f - 0.62f) / 30000.0f;   ///< Q106's current (R1164), mirrored by Q105 with its base at ground.

/// @brief @p v held within +/- @p limit.
inline float clip(float v, float limit) { return std::clamp(v, -limit, limit); }

/// @brief 2^x, to better than a millionth.
inline float pow2(float x)
{
    const float whole = std::floor(x + 0.5f);
    const float y = (x - whole) * 0.69314718f;
    const float e = 1.0f + y * (1.0f + y * (0.5f + y * (1.0f / 6.0f + y * (1.0f / 24.0f + y * (1.0f / 120.0f + y * (1.0f / 720.0f))))));
    return std::ldexp(e, static_cast<int>(whole));
}

/// @brief tan(x) for 0 <= x < 1.1.
inline float tanSmall(float x)
{
    const float x2 = x * x;
    return x * (105.0f - 10.0f * x2) / (105.0f - 45.0f * x2 + x2 * x2);
}

/// @brief A step of @p height at @p since samples before this one: what to add to this sample
///        and to the one before for the edge to stay inside the band.
inline void edge(float height, float since, float& before, float& now)
{
    before += height * 0.5f * since * since;
    now -= height * 0.5f * (1.0f - since) * (1.0f - since);
}

/// @brief The same for a corner: the slope changing by @p slope a sample.
inline void corner(float slope, float since, float& before, float& now)
{
    const float r = 1.0f - since;
    before += slope * since * since * since * (1.0f / 6.0f);
    now += slope * r * r * r * (1.0f / 6.0f);
}

/// @brief The VCA's linearized input: straight until one diode has nearly all of Id, then flat.
inline float diodes(float x)
{
    const float m = std::fabs(x);
    if (m <= 0.8f) return x;
    if (m >= 1.2f) return std::copysign(1.0f, x);
    const float t = (m - 0.8f) * 2.5f;
    return std::copysign(0.8f + 0.4f * (t - 0.5f * t * t), x);
}

/// @brief ln(1 + e^z): 0 far below 0, z far above it; a junction starting to conduct.
inline float softplus(float z) { return z > 20.0f ? z : std::log1p(std::exp(z)); }

/// @brief A 3310's time constant at knob @p k whose far end is @p end volts.
inline float envSeconds(float k, float end) { return envTau * std::exp(end * k / vt); }
/// @brief The share of the way to its aim an envelope goes in a step, at @p rate steps a second; @p volts as
///        envSeconds takes them.
inline float envCoefficient(float knob, float volts, float rate) { return 1.0f - std::exp(-1.0f / (rate * envSeconds(knob, volts))); }

/// @brief The resonance cell's gain for the share @p x of the current at 10: easing off as it rises.
inline float cellGain(float x) { return x / (1.0f + 0.6f * x); }
/// @brief The share (0..1) of its full current the resonance cell gets with RESONANCE at @p k.
inline float resShare(float k) { return pot(k, 15.0f, 200000.0f) / 7.5f; }
constexpr float perVolt = 2000.0f / 100000.0f;   ///< The filter's CV summer (U115-8, R1174 2K back).

/// @brief R1139 across R1165: the volts at Q105's base.
inline float glideBase(float k)
{
    k = std::clamp(k, 0.0f, 1.0f);
    const float across = k <= 0.0f ? 0.0f : 1.0f / (1.0f / 13000.0f + 1.0f / (k * 100000.0f));
    return 15.0f * across / (390000.0f + 160000.0f + across);
}

}  // namespace p1::circuit
