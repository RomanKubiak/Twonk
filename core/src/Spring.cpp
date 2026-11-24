#include "Spring.hpp"

#include <algorithm>
#include <cmath>

/// @file Spring.cpp
/// @brief The spring tank (see Spring.hpp).

namespace spring {

namespace {

constexpr double piD = 3.14159265358979323846;
constexpr float pi = 3.14159265358979f;
constexpr float rippleDb = 0.5f;        ///< the low-pass's passband ripple
constexpr float headroom = 0.78f;       ///< DAMP's corner at most this much of the loop's Nyquist
constexpr float wetGain = 2.2f;         ///< the springs' sum to about the level of what went in
constexpr float toneHz = 700.0f;        ///< TONE's tilt pivots here
constexpr float dcHz = 20.0f;
using f4 = Tank::f4;

/// @brief Where each spring sits in LENGTH's spread: a little apart even at SCATTER 0.
constexpr float spreadOf[4] = {-1.0f, -0.35f, 0.4f, 1.0f};
/// @brief How the input reaches each spring.
constexpr float inject[4] = {0.55f, 0.45f, 0.5f, 0.5f};

inline f4 splat(float x) { return f4{x, x, x, x}; }

/// @brief tanh to a few 1e-3, bounded at +-1: x (27 + x^2) / (27 + 9 x^2) on [-3, 3].
inline f4 softClip(f4 x)
{
    for (int i = 0; i < 4; ++i) x[i] = std::clamp(x[i], -3.0f, 3.0f);
    const f4 x2 = x * x;
    return x * (splat(27.0f) + x2) / (splat(27.0f) + splat(9.0f) * x2);
}

inline std::uint32_t xorshift(std::uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
inline float bipolar(std::uint32_t& s) { return static_cast<float>(xorshift(s) >> 8) * (2.0f / 16777216.0f) - 1.0f; }

unsigned int powerOfTwoAbove(unsigned int n)
{
    unsigned int p = 1;
    while (p < n) p <<= 1;
    return p;
}

}  // namespace

float lengthSeconds(float v) { return 0.02f * std::pow(10.0f, std::clamp(v, 0.0f, 1.0f)); }
float decaySeconds(float v) { return 0.3f * std::pow(10.0f / 0.3f, std::clamp(v, 0.0f, 1.0f)); }
float dampHz(float v) { return 500.0f * std::pow(24.0f, std::clamp(v, 0.0f, 1.0f)); }
float shapeCoefficient(float v) { return 0.75f * (2.0f * std::clamp(v, 0.0f, 1.0f) - 1.0f); }
float driveDb(float v) { return -6.0f + 30.0f * std::clamp(v, 0.0f, 1.0f); }
float predelaySeconds(float v) { return 0.2f * std::clamp(v, 0.0f, 1.0f); }

void Tank::prepare(float newRate)
{
    rate = newRate > 0.0f ? newRate : 48000.0f;
    // the longest spring at the full rate (DAMP at the top runs undivided), its spread and wander
    const float longest = lengthSeconds(1.0f) * 1.2f * rate + 64.0f;
    line.assign(powerOfTwoAbove(static_cast<unsigned int>(longest)), f4{});
    lineMask = static_cast<unsigned int>(line.size()) - 1;
    pre.assign(powerOfTwoAbove(static_cast<unsigned int>(predelaySeconds(1.0f) * rate) + 4), 0.0f);
    preMask = static_cast<unsigned int>(pre.size()) - 1;
    designedHz = -1.0f;
    reset();
}

void Tank::reset()
{
    std::fill(line.begin(), line.end(), f4{});
    std::fill(pre.begin(), pre.end(), 0.0f);
    linePos = prePos = 0;
    ap.fill(f4{});
    dcX = dcY = damped = f4{};
    down.fill(State{});
    upL.fill(State{});
    upR.fill(State{});
    wander = wanderTarget = f4{};
    wanderCount = 0;
    toneL = toneR = 0.0f;
    shakeEnv = 0.0f;
    phase = 0;
    primed = false;
}

void Tank::design(float hz)
{
    designedHz = hz;
    // Chebyshev I, order 10, its ripple band's edge at 1 rad/s; the bilinear transform warped
    // to put it at hz. Each conjugate pair one section, normalised to unity at DC.
    constexpr int order = 2 * lpSections;
    const double eps = std::sqrt(std::pow(10.0, rippleDb / 10.0) - 1.0);
    const double v0 = std::asinh(1.0 / eps) / order;
    const double k = std::tan(piD * std::min<double>(hz, 0.45 * rate) / rate);
    for (int i = 0; i < lpSections; ++i) {
        const double theta = (2.0 * i + 1.0) * piD / (2.0 * order);
        const double re = -std::sinh(v0) * std::sin(theta), im = std::cosh(v0) * std::cos(theta);
        const double b = -2.0 * re, w2 = re * re + im * im;
        const double a0 = 1.0 + b * k + w2 * k * k;
        Section& s = lp[static_cast<std::size_t>(i)];
        s.b0 = w2 * k * k / a0;
        s.b1 = 2.0 * s.b0;
        s.b2 = s.b0;
        s.a1 = (2.0 * w2 * k * k - 2.0) / a0;
        s.a2 = (1.0 - b * k + w2 * k * k) / a0;
    }
}

double Tank::lowpass(std::array<State, lpSections>& st, double x) const
{
    for (int i = 0; i < lpSections; ++i) {
        const Section& s = lp[static_cast<std::size_t>(i)];
        State& z = st[static_cast<std::size_t>(i)];
        const double y = s.b0 * x + z.z1;
        z.z1 = s.b1 * x - s.a1 * y + z.z2;
        z.z2 = s.b2 * x - s.a2 * y;
        x = y;
    }
    return x;
}

void Tank::process(float* left, float* right, unsigned int frames, const float* v)
{
    if (line.empty())
        return;
    // DAMP: the low-pass, and how far the loop's rate can come down under it
    const float hz = dampHz(v[damp]);
    if (hz != designedHz) design(hz);
    const int newDiv = std::clamp(static_cast<int>(headroom * rate / (2.0f * hz)), 1, maxDivider);
    if (newDiv != div) {
        lengthNow *= splat(static_cast<float>(div) / static_cast<float>(newDiv));   // the same time, counted at the new rate
        div = newDiv;
        if (phase >= div) phase = 0;
    }
    const float loopRate = rate / static_cast<float>(div);
    const int sections = std::max(1, static_cast<int>(std::lround(static_cast<float>(maxSections) / static_cast<float>(div))));

    // each spring's length and the gain that gives DECAY's RT60 over it
    const float len = lengthSeconds(v[length]);
    const float spread = 0.02f + 0.15f * v[scatter];
    const float rt60 = decaySeconds(v[decay]);
    f4 lengthTarget, gain;
    for (int i = 0; i < 4; ++i) {
        const float seconds = len * (1.0f + spread * spreadOf[i]);
        lengthTarget[i] = seconds * loopRate;
        gain[i] = std::pow(10.0f, -3.0f * seconds / rt60);
    }
    // the allpasses already delay by about one loop sample each (their mean over the band)
    const f4 lineTarget = lengthTarget - splat(static_cast<float>(sections));
    const float a = shapeCoefficient(v[shape]);
    f4 coefTarget;
    for (int i = 0; i < 4; ++i) coefTarget[i] = std::clamp(a * (1.0f + 0.06f * v[scatter] * spreadOf[i]), -0.8f, 0.8f);
    if (!primed) {
        lengthNow = lineTarget;
        coefNow = coefTarget;
        primed = true;
    }
    const float smooth = 1.0f - std::exp(-1.0f / (0.05f * loopRate));
    const float wanderSmooth = 1.0f - std::exp(-1.0f / (0.12f * loopRate));
    const float wanderDepth = v[chaos] * (0.004f * len * loopRate + 3.0f);
    const int wanderEvery = std::max(1, static_cast<int>(loopRate / 3.0f));
    const float dampC = 1.0f - std::exp(-2.0f * pi * std::min(hz, 0.49f * loopRate) / loopRate);
    const float dcR = 1.0f - 2.0f * pi * dcHz / loopRate;
    const float toneC = 1.0f - std::exp(-2.0f * pi * toneHz / loopRate);
    const float tilt = 2.0f * v[tone] - 1.0f;
    const float gHigh = std::exp2(1.5f * tilt), gLow = std::exp2(-1.5f * tilt);
    const float wide = v[width];
    const float gin = std::pow(10.0f, driveDb(v[drive]) / 20.0f);
    const float gout = wetGain / gin;
    const unsigned int preDelay = static_cast<unsigned int>(predelaySeconds(v[predelay]) * loopRate);
    const float wet = v[mix];
    const float shakeFall = std::exp(-1.0f / (0.03f * loopRate));
    // SHAKE: past half way, a knock (again only once it has come back down)
    if (v[shake] > 0.5f && shakeArmed) {
        shakeEnv = 1.0f;
        shakeArmed = false;
    } else if (v[shake] < 0.4f) {
        shakeArmed = true;
    }
    const float up = static_cast<float>(div);

    for (unsigned int n = 0; n < frames; ++n) {
        const float in = static_cast<float>(lowpass(down, 0.5 * (static_cast<double>(left[n]) + right[n])));
        float outL = 0.0f, outR = 0.0f;
        if (phase == 0) {
            // --- one loop sample
            pre[prePos] = in * gin;
            const float x = pre[(prePos - preDelay) & preMask];
            prePos = (prePos + 1) & preMask;
            if (--wanderCount <= 0) {
                wanderCount = wanderEvery;
                for (int i = 0; i < 4; ++i) wanderTarget[i] = bipolar(seed);
            }
            wander += splat(wanderSmooth) * (wanderTarget - wander);
            lengthNow += splat(smooth) * (lineTarget - lengthNow);
            coefNow += splat(smooth) * (coefTarget - coefNow);
            // each spring's end: cubic between the samples around its (moving) length
            f4 y;
            for (int i = 0; i < 4; ++i) {
                const float d = std::max(2.0f, lengthNow[i] + wanderDepth * (wander[i] + 1.0f));
                const auto whole = static_cast<unsigned int>(d);
                const float t = d - static_cast<float>(whole);
                const unsigned int at = linePos - whole;
                const float y0 = line[(at + 1) & lineMask][i], y1 = line[at & lineMask][i];
                const float y2 = line[(at - 1) & lineMask][i], y3 = line[(at - 2) & lineMask][i];
                const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
                const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                y[i] = ((c3 * t + c2) * t + c1) * t + y1;
            }
            // into each other (Householder: y - 2/4 of their sum), less what a pass loses
            const float half = 0.5f * (y[0] + y[1] + y[2] + y[3]);
            f4 u = gain * (y - splat(half));
            u += splat(x) * f4{inject[0], inject[1], inject[2], inject[3]};
            if (shakeEnv > 1e-4f) {
                for (int i = 0; i < 4; ++i) u[i] += 0.6f * shakeEnv * bipolar(seed);
                shakeEnv *= shakeFall;
            }
            u = softClip(u);
            // DC out, highs damped, then the dispersion
            dcY = u - dcX + splat(dcR) * dcY;
            dcX = u;
            damped += splat(dampC) * (dcY - damped);
            f4 s = damped;
            for (int k = 0; k < sections; ++k) {
                const f4 yk = coefNow * s + ap[static_cast<std::size_t>(k)];
                ap[static_cast<std::size_t>(k)] = s - coefNow * yk;
                s = yk;
            }
            line[linePos] = s;
            linePos = (linePos + 1) & lineMask;
            // out: the springs to stereo, tilted
            const float mid = 0.5f * (y[0] + y[1] + y[2] + y[3]);
            const float side = 0.5f * (y[0] - y[1] + y[2] - y[3]);
            const float l = mid + wide * side, r = mid - wide * side;
            toneL += toneC * (l - toneL);
            toneR += toneC * (r - toneR);
            outL = up * gout * (gLow * toneL + gHigh * (l - toneL));
            outR = up * gout * (gLow * toneR + gHigh * (r - toneR));
        }
        if (++phase >= div) phase = 0;
        // back to the full rate: zero-stuffed, through the low-pass
        const float wl = static_cast<float>(lowpass(upL, outL));
        const float wr = static_cast<float>(lowpass(upR, outR));
        left[n] += wet * (wl - left[n]);
        right[n] += wet * (wr - right[n]);
    }
}

}  // namespace spring
