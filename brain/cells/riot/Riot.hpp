#pragma once

/// @file Riot.hpp
/// @brief RIOT's engine: a compressor for drums that bites (a distortion which grows as it squeezes), with a
///        transient shaper in front, a crusher that follows the squeeze, a low bell and a duck on the clock.
///
///   in -> PUNCH, BODY -> squeeze -> BITE (at twice the rate) -> CRUSH -> WEIGHT, TONE -> PUMP -> MAKEUP -> CLIP -> MIX
///   the key (the sound itself, or the sidechain) -> KEY LOW -> SENS -> the squeeze, and GATE

#include <algorithm>
#include <array>
#include <cmath>

#include "cell/Halfband.hpp"

namespace riot {

enum Value { vSens, vRatio, vAttack, vRelease, vInTime, vKeyLow, vSidechain, vPunch, vBody, vGate, vBite, vCrush, vWeight, vFreq, vTone, vPump, vPumpRate,
             vAuto, vMakeup, vClip, vMix, valueCount };

struct Length { const char* name; double beats; };
constexpr std::array<Length, 9> releases{{{"1/64", 0.0625}, {"1/32", 0.125}, {"1/16T", 1.0 / 6}, {"1/16", 0.25}, {"1/8T", 1.0 / 3}, {"1/8", 0.5}, {"1/8D", 0.75}, {"1/4", 1.0}, {"1/2", 2.0}}};
constexpr std::array<Length, 6> pumps{{{"1/2", 2.0}, {"1/4", 1.0}, {"1/8D", 0.75}, {"1/8", 0.5}, {"1/8T", 1.0 / 3}, {"1/16", 0.25}}};

constexpr double pi = 3.14159265358979323846;
inline double dB(double gain) { return 20.0 * std::log10(gain); }
inline double gainOf(double decibels) { return std::exp(decibels * 0.11512925464970229); }

inline double threshold(double x) { return -48.0 * x; }                          ///< dB, for SENS
/// @brief How much of what is over the threshold is taken away. Past 0.9 of the knob more than all of it: a loud hit
///        comes out quieter than a soft one, and the room behind it louder than both.
inline double slope(double x) { return x < 0.9 ? 1.0 - std::pow(1.0 - x / 0.9, 2.0) : 1.0 + (x - 0.9) * 4.0; }
inline double attackSeconds(double x) { return 0.00005 * std::pow(1200.0, x); }  ///< 0.05 .. 60 ms
inline double releaseSeconds(double x) { return 0.015 * std::pow(80.0, x); }     ///< 15 ms .. 1.2 s
inline const Length& releaseLength(double x) { return releases[static_cast<std::size_t>(std::clamp(std::lround(x * (releases.size() - 1)), 0l, static_cast<long>(releases.size()) - 1))]; }
inline double keyHz(double x) { return 20.0 * std::pow(20.0, x); }               ///< 20 .. 400 Hz
inline double gateDb(double x) { return -70.0 + 60.0 * x; }
inline double bellHz(double x) { return 35.0 * std::pow(4.0, x); }               ///< 35 .. 140 Hz
inline double makeupDb(double x) { return 24.0 * x; }

/// @brief The static curve, dB taken away at a key of @p level dB; the knee is 6 dB wide.
inline double taken(double level, double thresh, double slant)
{
    const double over = level - thresh;
    if (over <= -3.0) return 0.0;
    return slant * (over >= 3.0 ? over : (over + 3.0) * (over + 3.0) / 12.0);
}
inline double autoGain(double thresh, double slant) { return std::min(taken(-8.0, thresh, slant) * 0.65, 26.0); }

struct Clock { double beat = 0.0, beatsPerFrame = 0.0; bool running = false; };

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    void bell(double hz, double q, double decibels, double rate)
    {
        const double A = std::pow(10.0, decibels / 40.0), w = 2.0 * pi * hz / rate, al = std::sin(w) / (2.0 * q), n = 1.0 / (1.0 + al / A);
        b0 = (1.0 + al * A) * n, b1 = -2.0 * std::cos(w) * n, b2 = (1.0 - al * A) * n, a1 = b1, a2 = (1.0 - al / A) * n;
    }
    double run(double in, double* z) const
    {
        const double out = b0 * in + z[0];
        z[0] = b1 * in - a1 * out + z[1], z[1] = b2 * in - a2 * out;
        return out;
    }
};

class Engine {
public:
    void prepare(double sampleRate)
    {
        fs = sampleRate;
        reset();
    }
    void reset()
    {
        for (Channel& c : ch) c = Channel{};
        env = shut = 0.0, fast = slow = tail = 1e-6, hold = 0, open = 1.0, dip = 1.0, shape = 1.0, glide = false;
        inPeak = outPeak = 0.0f, most = 0.0f;
    }

    /// @p key: the sidechain's pair, or null for the sound itself.
    void process(const float* const in[2], const float* const key[2], float* const out[2], unsigned frames, const float* v, const Clock& clock)
    {
        set(v, clock);
        for (unsigned i = 0; i < frames; ++i) {
            const double x[2] = {in[0][i], in[1][i]};
            inPeak = std::max(inPeak, static_cast<float>(std::max(std::fabs(x[0]), std::fabs(x[1]))));
            for (std::size_t k = 0; k < now.size(); ++k) now[k] += ease * (aim[k] - now[k]);

            // what it listens to: without the lows KEY LOW takes out, the louder of the two sides
            double heard = 0.0;
            for (int c = 0; c < 2; ++c) {
                double s = key ? static_cast<double>(key[c][i]) : x[c];
                for (double& z : ch[c].key) z += keyed * (s - z), s -= z;
                heard = std::max(heard, std::fabs(s));
            }
            const double level = heard + 1e-7;

            // the hit and its tail, told apart by followers of three speeds
            const double plain = std::max(std::fabs(x[0]), std::fabs(x[1])) + 1e-5;
            fast += (plain > fast ? fastUp : fastDown) * (plain - fast);
            slow += (plain > slow ? slowUp : fastDown) * (plain - slow);
            tail += (plain > tail ? fastUp : tailDown) * (plain - tail);
            const double hit = std::min(dB(fast / slow), 14.0), rest = std::min(dB(tail / fast), 16.0);
            const double want = std::max(hit, 0.0) * now[nPunch] + std::max(rest, 0.0) * now[nBody];
            shape += smooth * (gainOf(std::clamp(want, -30.0, 18.0)) - shape);

            // the gate, on the same key: open at once, shut after 30 ms
            if (gated) {
                if (dB(level) > now[nGate]) hold = static_cast<int>(0.03 * fs), shut = 1.0;
                else if (hold > 0) --hold;
                else shut = 0.0;
                open += (shut > open ? fastUp : gateDown) * (shut - open);
            }
            else open += smooth * (1.0 - open);

            // the squeeze
            const double over = taken(dB(level), now[nThresh], now[nSlope]);
            env += (over > env ? up : down * (env > 9.0 ? 1.6 : 1.0)) * (over - env);
            most = std::max(most, static_cast<float>(env));
            const double g = gainOf(-env) * open * shape;

            // the duck on the clock: down at the boundary, back up over the length
            double duck = 1.0;
            if (clock.running && now[nPump] > 0.001) {
                const double at = (clock.beat + clock.beatsPerFrame * i) / pumpBeats, p = at - std::floor(at);
                duck = 1.0 - now[nPump] * (1.0 - p) * (1.0 - p) * (1.0 - 0.3 * p);
            }
            dip += smooth * (duck - dip);

            // the drive makes up for what the squeeze took, and more: the harder it squeezes the more it distorts
            const double drive = (1.0 + 3.0 * now[nBite]) * gainOf(std::min(1.0, 4.0 * now[nBite]) * (0.9 + 0.5 * now[nBite]) * std::min(env, 30.0)), lean = 0.22 * now[nBite], leaned = std::tanh(lean);
            const double level2 = (1.0 + 0.5 * now[nBite]) / drive;
            const double loud = gainOf(now[nMakeup]), wetness = now[nMix];
            for (int c = 0; c < 2; ++c) {
                Channel& s = ch[c];
                double first = 0.0, second = 0.0;
                s.wetUp.run(x[c] * g, first, second);
                if (now[nBite] > 0.0005) {
                    first = (std::tanh(first * drive + lean) - leaned) * level2;
                    second = (std::tanh(second * drive + lean) - leaned) * level2;
                }
                double y = s.wetDown.run(first, second);
                s.direct += blocked * (y - s.direct), y -= s.direct;   // what the leaning leaves standing
                if (now[nCrush] > 0.0005) {   // fewer samples and bits the harder it squeezes
                    s.wait += 1.0 / (1.0 + now[nCrush] * now[nCrush] * (6.0 + 1.6 * std::min(env, 20.0)));
                    if (s.wait >= 1.0) {
                        s.wait -= std::floor(s.wait);
                        const double steps = gainOf((13.0 - 8.5 * now[nCrush]) * 6.02);
                        s.held = std::round(y * steps) / steps;
                    }
                    y += std::min(1.0, now[nCrush] * 4.0) * (s.held - y);
                }
                y = bell.run(y, s.bell);
                s.dark += darkTo * (y - s.dark), s.darker += darkTo * (s.dark - s.darker);
                if (now[nTone] < 0.0) y += std::min(1.0, -4.0 * now[nTone]) * (s.darker - y);
                else {
                    s.edge += edgeTo * (y - s.edge);
                    y += now[nTone] * 2.0 * (y - s.edge);
                }
                y *= dip * loud;
                if (clip) y = ceiling(y);
                s.dryUp.run(x[c], first, second);   // through the same filters, so that the two stay in step
                const double dry = s.dryDown.run(first, second);
                const double sum = dry + wetness * (y - dry);
                out[c][i] = static_cast<float>(std::isfinite(sum) ? sum : 0.0);
                outPeak = std::max(outPeak, std::fabs(out[c][i]));
            }
            if (!std::isfinite(env + ch[0].dark + ch[1].dark + fast + slow + tail)) reset();
        }
    }

    /// @brief The loudest in and out and the most dB taken away since the last call.
    void peaks(float& in, float& out, float& gone) { in = inPeak, out = outPeak, gone = most, inPeak = outPeak = most = 0.0f; }

private:
    enum Eased { nThresh, nSlope, nPunch, nBody, nGate, nBite, nCrush, nTone, nPump, nMakeup, nMix, easedCount };
    struct Channel {
        double key[2] = {}, direct = 0, held = 0, wait = 0, bell[2] = {}, dark = 0, darker = 0, edge = 0;
        cell::Doubler wetUp, dryUp;
        cell::Halver wetDown, dryDown;
    };
    static double ceiling(double y)   // straight to 0.7, then round to just under full scale
    {
        const double a = std::fabs(y);
        return a <= 0.7 ? y : std::copysign(0.7 + 0.28 * std::tanh((a - 0.7) / 0.28), y);
    }
    double pole(double seconds) const { return 1.0 - std::exp(-1.0 / (std::max(seconds, 1e-6) * fs)); }
    double pass(double hz) const { return 1.0 - std::exp(-2.0 * pi * std::min(hz, 0.45 * fs) / fs); }

    void set(const float* v, const Clock& clock)
    {
        const auto at = [v](int i) { return static_cast<double>(v[i]); };
        aim[nThresh] = threshold(at(vSens)), aim[nSlope] = slope(at(vRatio));
        aim[nPunch] = 1.6 * at(vPunch), aim[nBody] = at(vBody);
        gated = v[vGate] > 0.005f, aim[nGate] = gateDb(at(vGate));
        aim[nBite] = at(vBite), aim[nCrush] = at(vCrush), aim[nTone] = at(vTone), aim[nPump] = at(vPump), aim[nMix] = at(vMix);
        aim[nMakeup] = makeupDb(at(vMakeup)) + (v[vAuto] >= 0.5f ? autoGain(aim[nThresh], aim[nSlope]) : 0.0);
        if (!glide) now = aim, glide = true;
        ease = pole(0.01), smooth = pole(0.0008), blocked = pass(8.0);
        fastUp = pole(0.0004), fastDown = pole(0.035), slowUp = pole(0.014), tailDown = pole(0.45), gateDown = pole(0.025);
        double back = releaseSeconds(at(vRelease));
        if (v[vInTime] >= 0.5f && clock.beatsPerFrame > 0.0) back = releaseLength(at(vRelease)).beats / (clock.beatsPerFrame * fs) / 2.5;   // all but back by then
        up = pole(attackSeconds(at(vAttack))), down = pole(back);
        keyed = v[vKeyLow] > 0.005f ? pass(keyHz(at(vKeyLow))) : 0.0;
        pumpBeats = pumps[static_cast<std::size_t>(std::clamp(std::lround(at(vPumpRate)), 0l, static_cast<long>(pumps.size()) - 1))].beats;
        clip = v[vClip] >= 0.5f;
        if (v[vWeight] != weight || v[vFreq] != freq) weight = v[vWeight], freq = v[vFreq], bell.bell(bellHz(at(vFreq)), 1.1, 12.0 * at(vWeight), fs);
        darkTo = pass(18000.0 * std::pow(0.09, std::max(0.0, -at(vTone)))), edgeTo = pass(3500.0);
    }

    double fs = 48000.0;
    Channel ch[2];
    std::array<double, easedCount> aim{}, now{};
    Biquad bell;
    float weight = -1.0f, freq = -1.0f;
    double ease = 0, smooth = 0, blocked = 0, fastUp = 0, fastDown = 0, slowUp = 0, tailDown = 0, gateDown = 0, up = 0, down = 0, keyed = 0, darkTo = 1, edgeTo = 1, pumpBeats = 1;
    double env = 0, shut = 0, fast = 0, slow = 0, tail = 0, open = 1, dip = 1, shape = 1;
    int hold = 0;
    bool gated = false, clip = true, glide = false;
    float inPeak = 0, outPeak = 0, most = 0;
};

}  // namespace riot
