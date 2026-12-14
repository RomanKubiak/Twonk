#include "Drive.hpp"

#include "Fast.hpp"

#include <algorithm>
#include <cmath>

namespace odyssey {

namespace {

constexpr float twoPi = 6.2831853f;

/// @brief One-pole low-pass coefficient for a corner at @p fc.
///
/// The pole is mapped properly rather than with the usual a/(1+a) shortcut.
/// That shortcut is fine down low but never quite reaches 1, so a corner up
/// near Nyquist - the RAT's FILTER wide open is 32 kHz - still audibly smooths
/// the signal instead of passing it. A corner above Nyquist means nothing in a
/// sampled signal, so it is clamped there and the filter opens fully.
float lpCoeff(float fc, float fs) {
    const float f = std::fmin(fc, fs * 0.49f);
    return 1.0f - std::exp(-twoPi * f / fs);
}

float soft(float x) { return fast::tanh(x); }
float expfNeg(float x) { return fast::exp(-std::fabs(x)); }

/// @brief Asymmetric diode clipper: positive half softer than the negative.
float diode(float x) {
    float pos = 1.0f - expfNeg(x);
    float neg = -(1.0f - expfNeg(-x * 1.6f));
    return x >= 0.0f ? pos : neg;
}

/// @brief Low turn-on soft knee with even-harmonic bias (fuzz-face-ish).
float germanium(float x) {
    float b = x + 0.1f;
    float y = b / (1.0f + std::fabs(b * 1.8f));
    return y - 0.1f / (1.0f + 0.18f);
}

// ---------------------------------------------------------------------------
// ProCo RAT, from the General Guitar Gadgets "Rodent" schematic (a replica of
// the LM308 RAT, version B). The op-amp is a non-inverting stage whose gain leg
// is two series RC branches to ground, so the gain rises with frequency: that
// pre-emphasis, not the clipper, is why a RAT sounds like a RAT. The diodes
// (D1/D2, 1N914) shunt to ground through R6 1k AFTER the op-amp - a hard clip
// against a stiff source, quite unlike the Muff's feedback clipping.
// ---------------------------------------------------------------------------

constexpr float ratLeg1R = 560.0f;      ///< R4, with C5 4.7uF -> 60.5 Hz
constexpr float ratLeg1F = 60.5f;
constexpr float ratLeg2R = 47.0f;       ///< R5, with C6 2.2uF -> 1540 Hz
constexpr float ratLeg2F = 1540.0f;
constexpr float ratPotMax = 100000.0f;  ///< R3, the DISTORTION pot
constexpr float ratPotMin = 1000.0f;    ///< never all the way down
constexpr float ratComp = 100e-12f;     ///< C3 across the pot

/// Shunt clip through 1k into an anti-parallel 1N914 pair, swept in ngspice
/// and fitted over 0..6 V: 16 mV rms. The square root is a single instruction
/// on this core, and the curve is noticeably harder than a tanh.
constexpr float ratClipV = 0.645f;
float ratClip(float x) {
    const float r = x / ratClipV;
    return x / std::sqrt(1.0f + r * r);
}

/// The RAT runs at guitar level. Our voices arrive at +/-1, so drop them to a
/// hot pickup on the way in and bring the clipped result back up after.
constexpr float ratIn = 0.05f;
constexpr float ratOut = 1.0f / ratClipV;

/// C4 is 30 pF, the LM308's standard compensation, and the slew rate that goes
/// with it is 0.15 V/us. This is the one number here taken from a part's
/// specification rather than read off the schematic - and measuring it, it
/// turns out not to matter: the output is identical with the limit set a
/// thousand times higher. The gain ahead of it is so large that the signal
/// crosses the diodes' +/-0.645 V window in under half a sample, so the rounded
/// edges all happen outside the part of the swing the clipper keeps. It is left
/// in because it is what the part does, not because it is audible here.
constexpr float lm308Slew = 0.15e6f;    ///< volts per second

/// The pedal runs on one 9 V battery biased at half rail, and an LM308 does not
/// swing to the rails, so its output runs out of room around +/-4 V. Without
/// this the gain stage produces swings no battery could.
constexpr float lm308Rail = 4.0f;

// ---------------------------------------------------------------------------
// Sovtek "green Russian" Big Muff (version 7C), from Kit Rae's trace. Two
// identical transistor stages, each clipping through its own feedback path:
// 2x 1N914 in series with C7 .047uF from base to collector, with R15 470k and
// C11 470pF across them. Feedback clipping is soft and frequency-dependent,
// and each stage is a band-pass - 22.6 dB at 381 Hz, -3 dB at 63 Hz and 2.3 kHz
// - which is where the Muff's thickness comes from.
// ---------------------------------------------------------------------------

constexpr float muffHpF = 63.0f;
constexpr float muffLpF = 2295.0f;

/// One stage's compression, traced in ngspice with a 1 kHz amplitude ramp and
/// fitted to 6.0 mV rms. The linear term matters: the diodes never fully clamp,
/// because they only reach the base through .047uF.
constexpr float muffCeil = 0.320f;
constexpr float muffGain = 11.0f;
constexpr float muffLeak = 0.360f;
float muffStage(float x) {
    return muffCeil * soft(muffGain * x / muffCeil) + muffLeak * x;
}

constexpr float muffInScale = 0.1f;
constexpr float muffOut = 1.6f;

/// The tone stack: a treble leg (C9 .0039uF into R5 22k) and a bass leg
/// (R8 20k into C8 .01uF) blended by the 100k pot. The gap between them is the
/// Big Muff's mid scoop.
constexpr float muffTrebleF = 1855.0f;
constexpr float muffBassF = 796.0f;

// ---------------------------------------------------------------------------
// Wavefolder, from this project's own module (Documents/DipTrace/Projects/
// wavefolder). Eight half-wave rectifier stages, each turning on at a tap of a
// 2.5 V TL431 reference divided by five 1k resistors, summed against the direct
// signal: 100k in, 51k per fold, so each fold tips the slope by -1.96 and the
// transfer curve zig-zags. The knee is soft because each stage takes its
// feedback before the output diode, so the 1N4148 drop is never compensated.
// ---------------------------------------------------------------------------

constexpr float foldThresh[4] = {0.5f, 1.0f, 1.5f, 2.0f};
constexpr float foldWeight = 100.0f / 51.0f;
constexpr float foldKneeEnd = 0.9f;     ///< swept in ngspice: a parabola to here
constexpr float foldKneeK = 1.0f / (2.0f * foldKneeEnd);
constexpr float foldKneeOff = foldKneeEnd * 0.5f;

/// One fold stage: dead below the threshold, a parabola through the diode's
/// turn-on, then unity slope offset by half a diode drop. 27 mV rms against
/// the swept circuit over a 4 V range.
float foldKnee(float e) {
    if (e <= 0.0f) return 0.0f;
    if (e < foldKneeEnd) return e * e * foldKneeK;
    return e - foldKneeOff;
}

float wavefold(float x) {
    const float a = std::fabs(x);
    float y = a;
    float sign = -1.0f;
    for (const float t : foldThresh) {
        y += sign * foldWeight * foldKnee(a - t);
        sign = -sign;
    }
    return x < 0.0f ? -y : y;
}

constexpr float foldOut = 1.3f;

float shape(float x, DriveModel model) {
    switch (model) {
        case DriveModel::clip:      return std::clamp(x, -1.0f, 1.0f);
        case DriveModel::diode:     return diode(x);
        case DriveModel::germanium: return germanium(x);
        default:                    break;
    }
    return x;
}

}  // namespace

void Drive::init(float fsHz) {
    fs = fsHz;
    lastModel = DriveModel::none;
    lastDrive = -1.0f;
    lastTone = -1.0f;
    ratHp1 = ratHp2 = ratLp = ratPrev = ratFilt = 0.0f;
    muffHp[0] = muffHp[1] = muffLp[0] = muffLp[1] = 0.0f;
    muffPrev[0] = muffPrev[1] = 0.0f;
    toneHp = tonePrev = toneBass = 0.0f;
    toneLp = 0.0f;
    dc = 0.0f;
    dcPrevIn = 0.0f;
}

void Drive::recalc(const DrivePatch& p) {
    lastModel = p.model;
    lastDrive = p.drive;
    lastTone = p.tone;

    ratGain = ratPotMin + p.drive * (ratPotMax - ratPotMin);
    ratA1 = lpCoeff(ratLeg1F, fs);
    ratA2 = lpCoeff(ratLeg2F, fs);
    ratA3 = lpCoeff(1.0f / (twoPi * ratGain * ratComp), fs);
    ratSlewMax = lm308Slew / fs;
    // FILTER: R8 1k5 in series with the 100k pot, into C8 3300 pF. Our tone
    // runs dark-to-bright, the pedal's pot the other way, so it is flipped.
    const float filtR = 1500.0f + (1.0f - p.tone) * 100000.0f;
    ratFiltA = lpCoeff(1.0f / (twoPi * filtR * 3300e-12f), fs);

    muffIn = 0.02f + p.drive * 0.98f;
    muffHpA = lpCoeff(muffHpF, fs);
    muffLpA = lpCoeff(muffLpF, fs);
    toneHpA = lpCoeff(muffTrebleF, fs);
    toneLpA = lpCoeff(muffBassF, fs);

    foldGain = 1.0f + p.drive * 7.0f;

    genericToneA = lpCoeff(300.0f + p.tone * 6000.0f, fs);
}

float Drive::process(float in, const DrivePatch& p) {
    if (p.model == DriveModel::none || p.drive <= 0.0f) return in;

    if (p.model != lastModel || p.drive != lastDrive || p.tone != lastTone) recalc(p);

    float y;

    switch (p.model) {
        case DriveModel::rat: {
            const float x = in * ratIn;
            // Gain leg: two RC branches to ground, so the gain climbs with
            // frequency. Each branch is the high-pass half of a one-pole.
            ratHp1 += ratA1 * (x - ratHp1);
            ratHp2 += ratA2 * (x - ratHp2);
            float amp = x + ratGain * ((x - ratHp1) / ratLeg1R + (x - ratHp2) / ratLeg2R);
            // The 100 pF across the pot, then the LM308's slew limit.
            ratLp += ratA3 * (amp - ratLp);
            amp = std::clamp(ratLp, -lm308Rail, lm308Rail);
            const float step = std::clamp(amp - ratPrev, -ratSlewMax, ratSlewMax);
            amp = ratPrev + step;
            ratPrev = amp;
            // Shunt diodes to ground, then the FILTER low-pass.
            const float clipped = ratClip(amp);
            ratFilt += ratFiltA * (clipped - ratFilt);
            y = ratFilt * ratOut;
            break;
        }
        case DriveModel::bigMuff: {
            float x = in * muffIn * muffInScale;
            for (int s = 0; s < 2; ++s) {
                muffHp[s] += muffHpA * (x - muffHp[s]);
                const float hp = x - muffHp[s];
                const float sat = muffStage(hp);
                muffLp[s] += muffLpA * (sat - muffLp[s]);
                x = muffLp[s];
            }
            // Tone stack: treble leg against bass leg, blended by the pot.
            toneHp += toneHpA * (x - toneHp);
            const float treble = x - toneHp;
            toneBass += toneLpA * (x - toneBass);
            y = (p.tone * treble + (1.0f - p.tone) * toneBass) * muffOut;
            break;
        }
        case DriveModel::fold: {
            y = soft(wavefold(in * foldGain) * foldOut);
            toneLp += genericToneA * (y - toneLp);
            y = toneLp + p.tone * (y - toneLp);
            break;
        }
        default: {
            const float g = 1.0f + p.drive * 24.0f;
            y = shape(in * g, p.model);
            toneLp += genericToneA * (y - toneLp);
            y = toneLp + p.tone * (y - toneLp);
            break;
        }
    }

    // DC blocker (the asymmetric models add offset).
    const float hp = y - dcPrevIn + 0.995f * dc;
    dcPrevIn = y;
    dc = hp;

    return hp * p.level;
}

}  // namespace odyssey
