#pragma once

/// @file Analogue.hpp
/// @brief The PPG Wave's two voice boards behind the converters: for each voice the SSM2044 filter, the CEM3360
///        amplifier, and the resistors and capacitors that round off the steps of their control voltages.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "Board.hpp"

namespace ppg {

typedef float V __attribute__((vector_size(32)));   ///< The eight voices at once (two NEON registers on the brain).
static_assert(voiceCount == 8);
inline V all(float x) { return V{x, x, x, x, x, x, x, x}; }
inline V least(V a, V b) { return a < b ? a : b; }
inline V most(V a, V b) { return a > b ? a : b; }

/// @brief The control voltage's 256 steps in octaves: a key an octave up is 20 1/4 of them with KF at 3, 100 %.
constexpr float stepsPerOctave = 20.25f;
constexpr float openHz = 33300.0f;      ///< The filter's corner with its control voltage all the way up.
/// @brief How loud the amplifier is, in dB, at each eighth of its control voltage's way up: measured on Waldorf's own
///        PPG Wave 2.V, whose sustain was set to each.
constexpr float vcaFull = 239.0f;   ///< What the software sends at most.
constexpr float vcaDb[9] = {-130.0f, -66.5f, -42.5f, -28.2f, -18.6f, -11.1f, -5.6f, -1.8f, 0.0f};
inline float loudness(float cv)
{
    const float x = std::clamp(cv / vcaFull, 0.0f, 1.06f) * 8.0f;
    if (x < 0.02f) return 0.0f;
    const int i = std::min(static_cast<int>(x), 7);
    const float f = x - static_cast<float>(i), a = vcaDb[i], b = vcaDb[i + 1];
    const float slopeA = i ? (b - vcaDb[i - 1]) * 0.5f : b - a, slopeB = i < 7 ? (vcaDb[i + 2] - a) * 0.5f : b - a;
    const float db = a + f * (slopeA + f * (3.0f * (b - a) - 2.0f * slopeA - slopeB + f * (2.0f * (a - b) + slopeA + slopeB)));
    return std::exp2(db * 0.16609640f);
}
/// @brief Where the filter stands at a control voltage, in octaves under @ref openHz: even steps, and from its middle up
///        somewhat wider ones, as Waldorf's has it.
inline float octaves(float cv)
{
    return (cv - 255.0f) / stepsPerOctave - 0.6f + 0.25f * std::clamp((cv - 160.0f) / 16.0f, 0.0f, 1.0f) + 0.35f * std::clamp((cv - 195.0f) / 40.0f, 0.0f, 1.0f);
}
/// @brief What goes round the filter's four poles at each of the sixteen settings of EMPHASIS, and how much more goes in
///        to make up for it, measured on Waldorf's. Program 74, which the service manual has the resonance trimmed with
///        "directly before self-oscillation", sets the fourteenth; four poles are there at 4.
constexpr float loops[17] = {0.0f, 0.1f, 0.2f, 0.35f, 0.5f, 0.95f, 1.45f, 1.9f, 2.5f, 2.95f, 3.4f, 3.62f, 3.75f, 3.87f, 4.0f, 4.35f, 4.5f};
constexpr float makesUp[17] = {1.0f, 1.03f, 1.07f, 1.13f, 1.19f, 1.42f, 1.63f, 1.75f, 1.94f, 2.03f, 2.1f, 2.0f, 1.85f, 1.68f, 1.49f, 1.37f, 1.37f};
inline float between(const float (&table)[17], int dac)
{
    const int i = dac >> 4;
    return table[i] + (table[i + 1] - table[i]) * static_cast<float>(dac & 15) / 16.0f;
}

class Analogue {
public:
    static constexpr int over = 2, taps = 16, phases = 64;

    void prepare(double sampleRate)
    {
        rate = sampleRate * over;
        const double cut = std::min(46000.0, rate * 0.48) / frameRate;   // of the board's rate
        const auto bessel = [](double x) {
            double s = 1.0, t = 1.0;
            for (int k = 1; k < 30; ++k) t *= (x / (2.0 * k)) * (x / (2.0 * k)), s += t;
            return s;
        };
        for (int p = 0; p <= phases; ++p) {
            double sum = 0.0, h[taps];
            for (int i = 0; i < taps; ++i) {
                const double t = i - (taps / 2 - 1) - static_cast<double>(p) / phases, x = 2.0 * cut * t;
                const double r = t / (taps / 2), w = std::fabs(r) >= 1.0 ? 0.0 : bessel(7.0 * std::sqrt(1.0 - r * r));
                sum += h[i] = (std::fabs(x) < 1e-9 ? 1.0 : std::sin(M_PI * x) / (M_PI * x)) * w;
            }
            for (int i = 0; i < taps; ++i) fir[p][i] = static_cast<float>(h[i] / sum);
        }
        // the way down to the output's rate: half a band, 31 long
        double sum = 0.0, h[downTaps];
        for (int i = 0; i < downTaps; ++i) {
            const double t = i - (downTaps - 1) / 2, r = t / ((downTaps + 1) / 2), x = t * 0.93 / over * 1.0;
            sum += h[i] = (t == 0.0 ? 1.0 : std::sin(M_PI * x) / (M_PI * x)) * bessel(6.5 * std::sqrt(1.0 - r * r));
        }
        for (int i = 0; i < downTaps; ++i) down[i] = static_cast<float>(h[i] / sum);
        block = static_cast<float>(1.0 - std::exp(-2.0 * M_PI * 7.0 / rate));
        static constexpr double ohms[4] = {2.2e3 + 430e3, 2.2e3 + 100e3, 2.2e3 + 330e3, 2.2e3};   // 330 K and 100 K, each with its switch
        for (int e = 0; e < 4; ++e) ease[e] = static_cast<float>(1.0 - std::exp(-1.0 / (rate / stride * ohms[e] * 33e-9)));
        reset();
    }
    void reset()
    {
        std::memset(line, 0, sizeof line), std::memset(out, 0, sizeof out);
        s1 = s2 = s3 = s4 = dc = vca = V{};
        vcf = V{};
        lineAt = outAt = 0, at = 0.0;
    }
    /// @brief The voices of @p b that can be heard, as bits.
    unsigned int heard(const Board& b) const
    {
        unsigned int w = 0;
        for (int v = 0; v < voiceCount; ++v)
            if (vca[v] > 8.0f || b.cv[static_cast<std::size_t>(v)].vca > 8) w |= 1u << v;
        return w;
    }
    float amplitude(int v) const { return std::clamp(loudness(vca[v]), 0.0f, 1.0f); }
    float corner(int v) const { return vcf[v] / 255.0f; }

    /// @brief @p n samples of the output, what @p b's oscillators play through the eight voices. @p tune is the speed
    ///        its sound board runs at, 1 its own; @p left and @p right say how loud each voice is on each side.
    void run(Board& b, float* l, float* r, int n, double tune, V left, V right)
    {
        const unsigned int wanted = heard(b);
        V toVca, toVcf, loop, easeA, easeF;
        for (int v = 0; v < voiceCount; ++v) {
            const Cv& c = b.cv[static_cast<std::size_t>(v)];
            toVca[v] = c.vca, toVcf[v] = static_cast<float>(255 - c.vcf);
            loop[v] = between(loops, c.resonance), into[v] = between(makesUp, c.resonance) * drive;
            easeF[v] = ease[c.ease & 3], easeA[v] = ease[c.ease >> 2];
        }
        const double step = frameRate * tune / rate;
        for (int i = 0; i < n; ++i) {
            float sideL = 0.0f, sideR = 0.0f;
            for (int o = 0; o < over; ++o) {
                at += step;
                for (; at >= 1.0; at -= 1.0) {
                    if (fresh == 0) fresh = batch, b.frames(made, batch, wanted);
                    std::memcpy(&line[lineAt], made[batch - fresh], sizeof(V)), std::memcpy(&line[lineAt + taps], made[batch - fresh], sizeof(V));
                    --fresh;
                    lineAt = (lineAt + 1) % taps;
                }
                if (--next <= 0) {
                    next = stride;
                    vca += (toVca - vca) * easeA, vcf += (toVcf - vcf) * easeF;
                    settle(loop);
                }
                if (wanted) {
                    const V y = voice();
                    V a = y * (gain += gainStep);
                    float x[2 * voiceCount];
                    V two[2] = {a * left, a * right};
                    std::memcpy(x, two, sizeof x);
                    sideL = x[0] + x[1] + x[2] + x[3] + (x[4] + x[5] + x[6] + x[7]), sideR = x[8] + x[9] + x[10] + x[11] + (x[12] + x[13] + x[14] + x[15]);
                } else {
                    sideL = sideR = 0.0f;
                }
                out[0][outAt] = out[0][outAt + downTaps] = sideL, out[1][outAt] = out[1][outAt + downTaps] = sideR;
                outAt = (outAt + 1) % downTaps;
            }
            float a = 0.0f, c = 0.0f;
            for (int k = 0; k < downTaps; ++k) a += down[k] * out[0][outAt + k], c += down[k] * out[1][outAt + k];
            l[i] = a, r[i] = c;
        }
    }

private:
    static constexpr int stride = 16, batch = 16, downTaps = 31;   ///< The control voltages move every 16 samples of twice the rate: 6 kHz.

    void settle(V loop)
    {
        V to, g;
        for (int v = 0; v < voiceCount; ++v) {
            to[v] = loudness(vca[v]);
            const float hz = std::min(openHz * std::exp2(octaves(vcf[v])), static_cast<float>(rate) * 0.45f);
            g[v] = std::tan(static_cast<float>(M_PI) * hz / static_cast<float>(rate));
        }
        gainStep = (to - gain) * (1.0f / stride);
        G = g / (1.0f + g), hold = 1.0f / (1.0f + g);
        k = loop, solve = 1.0f / (1.0f + k * G * G * G * G);
    }
    static V bend(V x)   // tanh, near enough
    {
        const V c = most(least(x, all(3.0f)), all(-3.0f)), q = c * c;
        return c * (27.0f + q) / (27.0f + 9.0f * q);
    }
    /// @brief One sample of all eight: the converters' steps smoothed into the rate, the filter, the coupling capacitor.
    V voice()
    {
        const float f = static_cast<float>(at) * phases;
        const int p = std::min(static_cast<int>(f), phases - 1);
        const float part = f - static_cast<float>(p);
        V x{};
        for (int i = 0; i < taps; ++i) x += line[lineAt + i] * (fir[p][i] + (fir[p + 1][i] - fir[p][i]) * part);
        // four poles round, the loop's present answer solved for; what goes round is rounded off, as its first pair does
        const V u0 = s1 * hold, u1 = s2 * hold, u2 = s3 * hold, u3 = s4 * hold;
        const V rest = ((u0 * G + u1) * G + u2) * G + u3;
        const V in = bend((x * into - k * rest) * solve);
        const V v1 = (in - s1) * G, y1 = v1 + s1, v2 = (y1 - s2) * G, y2 = v2 + s2, v3 = (y2 - s3) * G, y3 = v3 + s3, v4 = (y3 - s4) * G, y4 = v4 + s4;
        s1 = y1 + v1, s2 = y2 + v2, s3 = y3 + v3, s4 = y4 + v4;
        dc += (y4 - dc) * block;
        return (y4 - dc) * (1.0f / drive);
    }

    static constexpr float drive = 0.3f;
    double rate = 96000.0, at = 0.0;
    float fir[phases + 1][taps]{}, down[downTaps]{}, out[2][2 * downTaps]{}, ease[4]{}, block = 0.0f;
    alignas(32) V line[2 * taps]{};
    alignas(32) float made[batch][voiceCount]{};
    int lineAt = 0, outAt = 0, fresh = 0, next = 0;
    V s1{}, s2{}, s3{}, s4{}, dc{}, vca{}, vcf{}, gain{}, gainStep{}, G{}, hold{}, k{}, solve{}, into{};
};

}  // namespace ppg
