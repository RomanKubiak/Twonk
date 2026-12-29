#pragma once

// Two squares walk into a bandpass. C4 = 540/800 or it ain't phonk.
// Don't retune drunk.

namespace nb::cowbell
{
constexpr float kClassicLowerHz = 540.0f;
constexpr float kClassicUpperHz = 800.0f;
constexpr float kClassicRatio = kClassicUpperHz / kClassicLowerHz;
constexpr int kClassicRootMidi = 60;
constexpr float kTransposeMinSt = -60.0f;
constexpr float kTransposeMaxSt = 67.0f; // Full range. Just because.

constexpr float kPhaseBOffset = 0.37f;

constexpr float kWidthA = 0.478f;
constexpr float kWidthB = 0.480f;
constexpr float kWidthBiteTrimA = 0.020f;
constexpr float kWidthBiteTrimB = -0.016f;

constexpr float kDecayBaseSeconds = 0.030f;
constexpr float kDecaySpanSeconds = 0.050f;
constexpr float kDecayCurve = 1.50f;
constexpr float kTransientBaseSeconds = 0.0010f;
constexpr float kTransientBiteSpan = 0.0012f;
constexpr float kBodyFastMix = 0.78f;
constexpr float kBodySlowMix = 0.22f;
constexpr float kMaxAgeSeconds = 0.55f;
constexpr float kSilenceThreshold = 0.004f;

constexpr float kLowerMixBase = 0.55f;
constexpr float kLowerMixBiteTrim = -0.045f;
constexpr float kInteractionBase = 0.0035f;
constexpr float kInteractionBiteGain = 0.0090f;
constexpr float kTransientPairBase = 0.18f;
constexpr float kTransientPairBiteGain = 0.045f;
constexpr float kTransientRingMix = 0.016f;

constexpr float kBandCentreBaseHz = 780.0f;
constexpr float kBandCentreToneSpanHz = 180.0f;
constexpr float kBandCentreBiteTrimHz = 20.0f;
constexpr float kBandQBase = 2.85f;
constexpr float kBandQDarkAdd = 0.65f;
constexpr float kBandGain = 1.65f;
constexpr float kFocusBase = 0.48f;
constexpr float kFocusToneSpan = 0.16f;

constexpr float kDriveGain = 0.96f;
constexpr float kDriveCurve = 11.0f; // ~13x at max. Behave.
constexpr float kDriveLevelComp = 0.15f;
constexpr float kDriveBias = 0.012f;
constexpr float kDriveTrim = 0.004f;
constexpr float kDampBaseHz = 15500.0f;
constexpr float kDampToneSpanHz = 6000.0f;
constexpr float kOutputBase = 0.80f;
constexpr float kOutputToneTrim = 0.08f;
constexpr float kOutputScale = 0.62f;

constexpr float kGainHotKnee = 0.85f;
constexpr float kGainWetMax = 0.7f;
constexpr float kGainSatDrive = 5.0f;
constexpr float kGainSatMakeup = 0.5f;
constexpr float kGainClipTrip = 0.38f;
constexpr float kGainHotBoost = 0.9f;
}
