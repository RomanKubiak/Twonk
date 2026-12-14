#include "Tube2k2m.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

/// @file Tube2k2m.cpp
/// @brief The 2K2M compressor, stage by stage (see Tube2k2m.hpp).

namespace k2m {

namespace {

constexpr float pi = 3.14159265358979f;
constexpr float ia0 = 2.48e-3f;      ///< plate current at -0.5 V, screen 75 V (0.95 mA/V / k)
constexpr float kSlope = 0.383f;     ///< ln(0.95 / 0.025) / 9.5 V
constexpr float gridR = 1500.0f;     ///< a positive grid as a resistor to the filament
constexpr float kneeV = 15.0f;       ///< the lowest a plate gets (the pentode's knee)
constexpr float kneeSoft = 6.0f;
constexpr float screenCrunch = 47.0f / 75.0f;
constexpr float dbPerVolt = 8.6858896f * kSlope;   ///< 20 log10(e) k: V1's gain per volt of bias

/// @brief 2^p to about 1e-4 relative.
inline float fastExp2(float p)
{
    p = std::clamp(p, -126.0f, 126.0f);
    const float whole = std::floor(p);
    const float z = p - whole;
    const float poly = 1.0f + z * (0.69314718f + z * (0.24022651f + z * (0.05550411f + z * 0.00961813f)));
    const std::uint32_t bits = static_cast<std::uint32_t>(static_cast<int>(whole) + 127) << 23;
    float scale;
    std::memcpy(&scale, &bits, sizeof scale);
    return poly * scale;
}
inline float fastExp(float x) { return fastExp2(x * 1.44269504f); }

/// @brief A grid fed from @p e through @p source ohms: above 0 V it conducts into ~1.5k, so it
///        follows only a fraction. @p current: what flows into it.
inline float grid(float e, float source, float& current)
{
    if (e <= 0.0f) {
        current = 0.0f;
        return e;
    }
    const float vg = e * (gridR / (gridR + source));
    current = (e - vg) / source;
    return vg;
}

/// @brief A plate fed through @p load from B+: it cannot fall past the knee.
inline float plate(float bplus, float load, float ia)
{
    const float lin = bplus - load * ia;
    if (lin > kneeV + 6.0f * kneeSoft) return lin;
    return kneeV + kneeSoft * std::log1p(std::exp((lin - kneeV) / kneeSoft));
}

inline float onePoleHp(float rc, float dt) { return rc / (rc + dt); }

}  // namespace

float plateCurrent(float vg, float s)
{
    const float x = std::min(vg / s, 0.6f);   // a positive grid is limited where it is fed
    return s * std::sqrt(s) * ia0 * fastExp(kSlope * (x + 0.5f));
}

float logTaper(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return (std::pow(81.0f, x) - 1.0f) / 80.0f;   // 10 % at half way
}

void Unit::prepare(float sampleRate)
{
    rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
    dt = 1.0f / rate;
    reset();
}

void Unit::reset()
{
    cv = biasNow;
    scHpX = scHpY = c1X = c1Y = 0.0f;
    for (Path& p : paths) p = Path{};
    // the plates at idle, so the high-passes start settled (no thump on the first block)
    for (Path& p : paths) {
        const float va = plate(circuit.bplus, circuit.r2, plateCurrent(cv));
        const float vb = plate(circuit.bplus, circuit.r2, circuit.mismatch * plateCurrent(cv));
        p.v1HpX = circuit.pushPull ? 0.5f * (va - vb) : va;
        p.t3X = plateCurrent(circuit.v2Bias, screenNow);   // V2 at idle: T3 has nothing to pass yet
    }
    c1X = plate(circuit.bplus, circuit.r4, plateCurrent(0.0f));
    scHpX = circuit.scSource == Circuit::scGrid ? cv : 0.0f;
}

float Unit::stage(Path& p, float a, float drive, float driveR, float s2, float& gridCurrent)
{
    // V1: the audio on the control voltage; one tube, or two with the audio in opposition
    float x1, ig = 0.0f;
    if (circuit.pushPull) {
        float iga, igb;
        const float va = plate(circuit.bplus, circuit.r2, plateCurrent(grid(cv + a, circuit.inputGridR, iga)));
        const float vb = plate(circuit.bplus, circuit.r2, circuit.mismatch * plateCurrent(grid(cv - a, circuit.inputGridR, igb)));
        x1 = 0.5f * (va - vb);
        ig = iga + igb;
    } else {
        x1 = plate(circuit.bplus, circuit.r2, plateCurrent(grid(cv + a, circuit.inputGridR, ig)));
    }
    gridCurrent += ig;
    // C2 into RV_DRV: what moves at V1's plate, control voltage and all, reaches V2's grid
    const float hp = onePoleHp(circuit.c2 * circuit.rDrive, dt);
    p.v1HpY = hp * (p.v1HpY + x1 - p.v1HpX);
    p.v1HpX = x1;
    p.x1 = p.v1HpY;
    float ig2;
    const float vg2 = grid(circuit.v2Bias + drive * p.v1HpY, driveR, ig2);
    p.v1HpY -= ig2 * dt / circuit.c2;   // the grid current charges C2: the bias walks down (blocking)
    v2GridPeak = std::max(v2GridPeak, vg2);
    const float ia2 = plateCurrent(vg2, s2);
    // T3: only what changes, from its low corner up
    const float t3 = onePoleHp(1.0f / (2.0f * pi * circuit.t3LowHz), dt);
    p.t3Y = t3 * (p.t3Y + ia2 - p.t3X);
    p.t3X = ia2;
    return -p.t3Y * circuit.t3Load * circuit.t3Ratio;
}

float Unit::process(float* left, float* right, unsigned int frames, const Settings& s, const float* external)
{
    const Circuit& c = circuit;
    const float bias = c.biasMax * std::clamp(s.bias, 0.0f, 1.0f);
    biasNow = bias;
    screenNow = s.crunch ? screenCrunch : 1.0f;
    const float inGain = std::pow(10.0f, s.inputDb / 20.0f);
    const float outGain = std::pow(10.0f, s.outputDb / 20.0f);
    const float s2 = s.crunch ? screenCrunch : 1.0f;
    const float drive = std::max(logTaper(s.drive), 0.003f);
    const float driveR = c.rDrive * drive * (1.0f - drive) + 4700.0f;   // the wiper's resistance, and R6
    // the level out at idle, small signal, is the level in: INPUT and DRIVE set how hard the
    // tubes work, not how loud the result is
    const float s1 = kSlope * plateCurrent(bias);
    const float sv2 = kSlope / s2 * plateCurrent(c.v2Bias, s2);
    const float scale = outGain / (inGain * s1 * c.r2 * drive * sv2 * c.t3Load * c.t3Ratio);
    // the sidechain's filters and the detector's resistances
    // the high-pass's resistance: R_HP with R5, and on a feedback sidechain the divider ahead of it
    const float divider = c.scSource == Circuit::scOutput ? 470000.0f * 220000.0f / 690000.0f : 0.0f;
    const float scR = s.external ? 4700.0f + 600.0f : 1.0f / (1.0f / c.rHp + 1.0f / 1.0e6f) + divider;
    const float scC = c.scHpC[std::clamp(s.scHpf, 0, 1)];
    const float scHp = onePoleHp(scR * scC, dt);
    const float thr = std::clamp(c.thresholdLog ? logTaper(s.threshold) : s.threshold, 0.0f, 1.0f);
    const float rTop = c.r4 + (1.0f - thr) * c.rThr, rBottom = thr * c.rThr;
    const float rth = rBottom > 0.0f ? rTop * rBottom / (rTop + rBottom) : 0.0f;
    const float vthGain = thr * c.rThr / (c.r4 + c.rThr) * c.t2Half;
    const float rCharge = rth * c.t2Half * c.t2Half + c.rAttMin + c.rAtt * std::clamp(s.attack, 0.0f, 1.0f) + 30.0f;
    const float rRelease = c.rRelMin + c.rRel * logTaper(s.release);
    const float c1Hp = onePoleHp(0.22e-6f * (c.r4 + c.rThr), dt);
    const float dtc = dt / c.ct;
    const float mix = std::clamp(s.mix, 0.0f, 1.0f);
    float mostCv = 0.0f;
    v2GridPeak = -100.0f;
    for (unsigned int i = 0; i < frames; ++i) {
        const float dryL = left[i], dryR = right[i];
        const float aL = dryL * inGain, aR = dryR * inGain;
        // the sidechain's source: V1's grid node (the control voltage under the audio), T1's
        // primary, or the EXT jack
        float sc;
        if (s.external) sc = external ? external[i] : 0.0f;
        else if (c.scSource == Circuit::scOutput) sc = 0.5f * (paths[0].x1 + paths[1].x1) * c.scOutputDivider;   // last sample's
        else sc = 0.5f * (aL + aR) + (c.scSource == Circuit::scGrid ? cv : 0.0f);
        if (!s.external) {
            scHpY = scHp * (scHpY + sc - scHpX);
            scHpX = sc;
            sc = scHpY;
        }
        float ig3;
        const float vg3 = grid(sc, scR + 4700.0f, ig3);
        if (!s.external) scHpY -= ig3 * dt / scC;   // V3's grid current charges C_HP: grid-leak bias
        const float va3 = plate(c.bplus, c.r4, plateCurrent(vg3));
        c1Y = c1Hp * (c1Y + va3 - c1X);
        c1X = va3;
        // T2 and the rectifier: the lower of the two ends pulls C_t down through the diodes
        const float e = std::fabs(c1Y * vthGain);
        const float over = cv - (c.diodeDrop - e);
        const float iCharge = over > 0.0f ? over / rCharge : 0.0f;
        // the audio: each channel's own V1 and V2 on the shared control voltage
        float ig1 = 0.0f;
        const float wetL = stage(paths[0], aL, drive, driveR, s2, ig1) * scale;
        const float wetR = stage(paths[1], aR, drive, driveR, s2, ig1) * scale;
        // C_t: charged by the rectifier and V1's grid current, back to the bias through RELEASE
        cv += dtc * ((bias - cv) / rRelease - iCharge - ig1);
        cv = std::max(cv, -40.0f);
        mostCv = std::min(mostCv, cv - bias);
        left[i] = dryL + mix * (wetL - dryL);
        right[i] = dryR + mix * (wetR - dryR);
    }
    return std::max(0.0f, -mostCv * dbPerVolt);
}

}  // namespace k2m
