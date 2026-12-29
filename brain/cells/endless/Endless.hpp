#pragma once

/// @file Endless.hpp
/// @brief ENDLESS's engine: a guitar pedal's sustainer, and behind it a second one that does not depend on the string.
///
/// A compressor can only lift what is still there: once the string is under the noise, the note is over. So the
/// engine also listens for the note's partials (a transform of 85 ms, 47 times a second), and keeps a sine for each.
/// While the string sounds, a sine only makes up for what the string has lost, in phase with it; when the string is
/// gone the sine is the note, for as long as LENGTH says, or for ever. The sum goes through the pedal's compressor.
///
///   in --GATE--> (+) --> SUSTAIN (compressor) --> HEAT --> TONE --> LEVEL --> MIX
///    |            ^
///    +-> partials +-- RING, with an octave below and above, DRIFT, WIDTH

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

#include "cell/Halfband.hpp"

namespace endless {

enum Value { vSustain, vAttack, vLength, vRing, vBloom, vNotes, vHold, vClear, vSense, vDamp, vDown, vUp, vDrift, vWidth, vHeat, vTone, vGate, vLevel, vMix, valueCount };

constexpr double pi = 3.14159265358979323846;
constexpr int voices = 64;                                                        ///< partials held at once

inline double sustainDb(double x) { return 54.0 * x; }                            ///< how far a quiet note is lifted at most
inline double attackSeconds(double x) { return 0.001 * std::pow(200.0, x); }      ///< 1 .. 200 ms
inline bool forever(double x) { return x > 0.985; }
inline double lengthSeconds(double x) { return std::pow(120.0, x / 0.985); }      ///< to -60 dB: 1 s .. 2 min
inline double bloomSeconds(double x) { return 0.012 * std::pow(250.0, x); }       ///< 12 ms .. 3 s
inline double senseDb(double x) { return -30.0 - 50.0 * x; }                      ///< the quietest partial it takes
inline double gateDb(double x) { return -90.0 + 60.0 * x; }
inline double levelDb(double x) { return 24.0 * x; }
inline double gainOf(double decibels) { return std::exp(decibels * 0.11512925464970229); }

/// @brief A forward transform of a power of two.
class Transform {
public:
    void prepare(int size)
    {
        n = size, turn.resize(static_cast<std::size_t>(n / 2)), place.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n / 2; ++i) turn[static_cast<std::size_t>(i)] = std::polar(1.0f, static_cast<float>(-2.0 * pi * i / n));
        for (int i = 0, j = 0; i < n; ++i) {
            place[static_cast<std::size_t>(i)] = j;
            int bit = n >> 1;
            for (; bit > 0 && (j & bit); bit >>= 1) j ^= bit;
            j |= bit;
        }
    }
    /// @brief @p x real, its order as heard; @p out gets n complex numbers.
    void run(const float* x, std::complex<float>* out) const
    {
        for (int i = 0; i < n; ++i) out[place[static_cast<std::size_t>(i)]] = x[i];
        for (int half = 1; half < n; half *= 2) {
            const int step = n / (2 * half);
            for (int from = 0; from < n; from += 2 * half)
                for (int k = 0; k < half; ++k) {
                    const std::complex<float> w = turn[static_cast<std::size_t>(k * step)], a = out[from + k], b = out[from + k + half];
                    const std::complex<float> t(b.real() * w.real() - b.imag() * w.imag(), b.real() * w.imag() + b.imag() * w.real());
                    out[from + k] = a + t, out[from + k + half] = a - t;
                }
        }
    }

private:
    int n = 0;
    std::vector<std::complex<float>> turn;
    std::vector<int> place;
};

/// @brief A partial it holds.
struct Partial {
    bool on = false, leaving = false;
    int seen = 0, missed = 0, era = 0;     ///< analyses in a row that found it (it sounds from the third), or did not
    double hz = 0, held = 0, live = 0;     ///< its pitch, how loud it is kept, how loud the string has it now
    double pull = 0;                       ///< turned by this much more until the next analysis, to stay in phase with the string
    float place = 0;                       ///< -1 .. 1, its side with WIDTH
    double wander = 0, rate = 0;           ///< DRIFT's own slow wave
    int young = 0;                         ///< analyses since it was struck, counted down
    bool fresh() const { return on && young > 0; }
};

class Engine {
public:
    void prepare(double sampleRate)
    {
        fs = sampleRate;
        size = fs > 60000.0 ? 8192 : 4096, hop = size / 4;
        transform.prepare(size);
        const auto n = static_cast<std::size_t>(size);
        line.assign(n, 0.0f), bent.assign(n, 0.0f), window.resize(n), bins.assign(n, {}), loud.assign(n / 2 + 1, 0.0f);
        for (std::size_t i = 0; i < n; ++i) window[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * pi * static_cast<double>(i) / size));
        reset();
    }
    void reset()
    {
        std::fill(line.begin(), line.end(), 0.0f);
        at = 0, until = hop, era = 0, sinceOnset = 1 << 20, sinceEra = 1 << 20;
        part.fill(Partial{});
        c.fill(1.0f), s.fill(0.0f), tc.fill(1.0f), ts.fill(0.0f), amp.fill(0.0f), step.fill(0.0f), left.fill(0.7f), right.fill(0.7f), below.fill(0.0f), above.fill(0.0f);
        env = 0, gain = 1, quick = slow = 1e-6, open = 0, gated = 0;
        ch[0] = ch[1] = Channel{};
        inPeak = outPeak = 0, glide = false;
    }

    void process(const float* const in[2], float* const out[2], unsigned frames, const float* v)
    {
        set(v);
        for (unsigned i = 0; i < frames; ++i) {
            const double x[2] = {in[0][i], in[1][i]};
            const double plain = std::max(std::fabs(x[0]), std::fabs(x[1]));
            inPeak = std::max(inPeak, static_cast<float>(plain));
            for (std::size_t k = 0; k < now.size(); ++k) now[k] += ease * (aim[k] - now[k]);

            // a string struck anew: quicker up than the slow follower
            quick += (plain > quick ? quickUp : quickDown) * (plain - quick);
            slow += slowBoth * (plain - slow);
            if (quick > 1.6 * slow + 1e-4) sinceOnset = 0;
            else sinceOnset = std::min(sinceOnset + 1, 1 << 20);
            sinceEra = std::min(sinceEra + 1, 1 << 20);

            // the line it listens to
            line[static_cast<std::size_t>(at)] = std::isfinite(in[0][i] + in[1][i]) ? 0.5f * (in[0][i] + in[1][i]) : 0.0f;
            at = (at + 1) & (size - 1);

            float a = 0.0f, b = 0.0f;
            if (sounding) bank(a, b);
            if (--until <= 0) until = hop, analyse(v);

            gated = quick > gate ? 1.0 : quick < gate * 0.6 ? 0.0 : gated;
            open += (gated > open ? quickUp : shutting) * (gated - open);
            const double held[2] = {static_cast<double>(a) * now[nRing], static_cast<double>(b) * now[nRing]};
            double y[2];
            for (int c2 = 0; c2 < 2; ++c2) y[c2] = x[c2] * open + held[c2];

            // the pedal: as much gain as SUSTAIN says, less the louder it already is
            const double level = std::max(std::fabs(y[0]), std::fabs(y[1]));
            env += (level > env ? envUp : envDown) * (level - env);
            const double most = now[nSustain], want = most / (1.0 + (most - 1.0) * env / 0.22);
            gain += (want < gain ? attack : envDown) * (want - gain);

            const double drive = now[nHeat], back = drive > 1.001 ? (0.25 + 0.75 / std::sqrt(drive)) / std::tanh(std::min(drive * 0.5, 3.0)) * 0.5 : 1.0;
            for (int k = 0; k < 2; ++k) {
                Channel& u = ch[k];
                double first = 0, second = 0;
                u.wetUp.run(y[k] * gain, first, second);
                if (drive > 1.001) first = std::tanh(first * drive) * back, second = std::tanh(second * drive) * back;
                double z = u.wetDown.run(first, second);
                u.dark += darkTo * (z - u.dark), u.darker += darkTo * (u.dark - u.darker);
                if (now[nTone] < 0.0) z += std::min(1.0, -4.0 * now[nTone]) * (u.darker - z);
                else u.edge += edgeTo * (z - u.edge), z += now[nTone] * 2.0 * (z - u.edge);
                z *= now[nLevel];
                const double big = std::fabs(z);
                if (big > 0.7) z = std::copysign(0.7 + 0.28 * std::tanh((big - 0.7) / 0.28), z);
                u.dryUp.run(x[k], first, second);
                const double dry = u.dryDown.run(first, second), sum = dry + now[nMix] * (z - dry);
                out[k][i] = static_cast<float>(std::isfinite(sum) ? sum : 0.0);
                outPeak = std::max(outPeak, std::fabs(out[k][i]));
            }
            if (!std::isfinite(env + gain + quick + slow + ch[0].dark + ch[1].dark)) reset();
        }
    }

    const std::array<Partial, voices>& partials() const { return part; }
    void peaks(float& in, float& out) { in = inPeak, out = outPeak, inPeak = outPeak = 0.0f; }
    double lift() const { return gain; }

private:
    enum Eased { nSustain, nRing, nHeat, nTone, nLevel, nMix, easedCount };
    struct Channel {
        double dark = 0, darker = 0, edge = 0;
        cell::Doubler wetUp, dryUp;
        cell::Halver wetDown, dryDown;
    };
    double pole(double seconds) const { return 1.0 - std::exp(-1.0 / (std::max(seconds, 1e-6) * fs)); }
    double pass(double hz) const { return 1.0 - std::exp(-2.0 * pi * std::min(hz, 0.45 * fs) / fs); }

    void set(const float* v)
    {
        const auto of = [v](int i) { return static_cast<double>(v[i]); };
        aim[nSustain] = gainOf(sustainDb(of(vSustain))), aim[nRing] = of(vRing), aim[nHeat] = 1.0 + 24.0 * of(vHeat) * of(vHeat);
        aim[nTone] = of(vTone), aim[nLevel] = gainOf(levelDb(of(vLevel))), aim[nMix] = of(vMix);
        if (!glide) now = aim, glide = true;
        ease = pole(0.01), quickUp = pole(0.0008), quickDown = pole(0.05), slowBoth = pole(0.09), shutting = pole(0.12);
        envUp = pole(0.002), envDown = pole(0.22), attack = pole(attackSeconds(of(vAttack)));
        gate = v[vGate] > 0.005f ? gainOf(gateDb(of(vGate))) : 0.0;
        darkTo = pass(16000.0 * std::pow(0.06, std::max(0.0, -of(vTone)))), edgeTo = pass(2800.0);
    }

    /// @brief One sample of the sines. Each turns at half its pitch: squared that is the note, as it is the octave
    ///        below, and the note squared the octave above.
    void bank(float& outL, float& outR)
    {
        float l = 0.0f, r = 0.0f;
        for (std::size_t i = 0; i < voices; ++i) {
            const float x = c[i] * tc[i] - s[i] * ts[i], y = c[i] * ts[i] + s[i] * tc[i];
            c[i] = x, s[i] = y;
            const float note = x * x - y * y;
            const float sum = amp[i] * (note + below[i] * x + above[i] * (2.0f * note * note - 1.0f));
            amp[i] += step[i];
            l += sum * left[i], r += sum * right[i];
        }
        outL = l, outR = r;
    }

    void analyse(const float* v)
    {
        const std::size_t n = static_cast<std::size_t>(size);
        for (std::size_t i = 0; i < n; ++i) bent[i] = line[(static_cast<std::size_t>(at) + i) & (n - 1)] * window[i];
        transform.run(bent.data(), bins.data());
        const float unit = 4.0f / static_cast<float>(size);   // a sine's amplitude in its bin
        for (std::size_t k = 0; k < loud.size(); ++k) loud[k] = std::abs(bins[k]) * unit;

        const bool frozen = v[vHold] >= 0.5f, clear = v[vClear] >= 0.5f, stack = v[vNotes] >= 0.5f;
        const double floor = gainOf(senseDb(static_cast<double>(v[vSense]))), wide = fs / size;
        for (Partial& p : part) p.live = 0.0, p.pull = 0.0, ++p.missed;
        // a session frozen or cleared takes nothing new
        const int top = std::min(static_cast<int>(7000.0 / wide), size / 2 - 6);
        double strongest = 0.0;
        for (int k = 3; k < top; ++k) strongest = std::max(strongest, static_cast<double>(loud[static_cast<std::size_t>(k)]));
        for (int k = 3; k < top; ++k) {
            const float* m = &loud[static_cast<std::size_t>(k)];
            if (m[0] < floor * 0.5 || m[0] <= m[-1] || m[0] < m[1] || m[0] < strongest * 0.002) continue;
            if (std::max({m[-2], m[-3], m[2], m[3], m[4], m[k > 3 ? -4 : -3]}) > 18.0f * m[0]) continue;   // a stronger one's skirt
            // between the bins, from the two sides, as the window has it
            const bool upper = m[1] > m[-1];
            const double ratio = static_cast<double>((upper ? m[1] : m[-1]) / m[0]), off = std::clamp((2.0 * ratio - 1.0) / (ratio + 1.0), -0.1, 0.6) * (upper ? 1.0 : -1.0);
            const double lobe = std::fabs(off) < 1e-4 ? 1.0 : std::sin(pi * off) / (pi * off) / (1.0 - off * off);
            const double hz = (k + off) * wide, size1 = static_cast<double>(m[0]) / lobe;
            if (size1 < floor) continue;
            found(hz, size1, std::arg(bins[static_cast<std::size_t>(k)]) + pi * k, frozen || clear);
        }
        // a new note: struck just now, and something new or louder in it (struck set by found)
        if (struck) {
            struck = false;
            if (sinceEra > static_cast<int>(0.15 * fs)) {
                ++era, sinceEra = 0;
                for (Partial& p : part) if (p.fresh()) p.era = era;
            }
        }

        const double length = static_cast<double>(v[vLength]), seconds = hop / fs, bloom = bloomSeconds(static_cast<double>(v[vBloom]));
        const double come = 1.0 - std::exp(-seconds / bloom), go = 1.0 - std::exp(-seconds / (0.05 + 0.4 * bloom)), drift = static_cast<double>(v[vDrift]);
        const double wideness = static_cast<double>(v[vWidth]);
        sounding = false;
        for (std::size_t i = 0; i < voices; ++i) {
            Partial& p = part[i];
            if (!p.on) { step[i] = 0.0f, amp[i] = 0.0f; continue; }
            if (p.seen < 3 && p.missed > 0) { p.on = false, step[i] = 0.0f, amp[i] = 0.0f; continue; }   // it was the pick
            if (!frozen && !forever(length) && p.live < p.held) p.held *= std::exp(-6.9078 * seconds * (1.0 + 3.0 * static_cast<double>(v[vDamp]) * p.hz / 1000.0) / lengthSeconds(length));
            if (clear || (!stack && !frozen && p.era < era && p.live < 0.5 * p.held)) p.leaving = true;
            p.wander += 2.0 * pi * p.rate * seconds;
            const double alone = p.held > 0.0 ? std::clamp(1.0 - p.live / p.held, 0.0, 1.0) : 0.0;   // 0: the string still has it all
            double target = p.leaving || p.seen < 3 ? 0.0 : std::max(0.0, p.held - p.live) * (1.0 + 0.6 * drift * alone * std::sin(p.wander));
            const double was = static_cast<double>(amp[i]);
            target = was + (target > was ? come : go) * (target - was);
            step[i] = static_cast<float>((target - was) / hop);
            if ((p.leaving && target < 2e-6) || p.held < 3e-6) { p = Partial{}, amp[i] = 0.0f, step[i] = 0.0f; continue; }
            sounding = true;
            const double cents = 9.0 * drift * alone * std::sin(0.77 * p.wander + 2.0 * static_cast<double>(p.place));
            const double turn = pi * p.hz * std::exp2(cents / 1200.0) / fs + 0.5 * p.pull / hop;   // half its pitch
            tc[i] = static_cast<float>(std::cos(turn)), ts[i] = static_cast<float>(std::sin(turn));
            const float norm = 1.0f / std::sqrt(std::max(c[i] * c[i] + s[i] * s[i], 1e-12f));
            c[i] *= norm, s[i] *= norm;
            const double pan = 0.25 * pi * (1.0 + 0.9 * wideness * alone * static_cast<double>(p.place));
            left[i] = static_cast<float>(1.41421356 * std::cos(pan)), right[i] = static_cast<float>(1.41421356 * std::sin(pan));
            below[i] = v[vDown], above[i] = p.hz < fs * 0.22 ? v[vUp] : 0.0f;
        }
    }

    /// @brief The transform has a partial at @p hz, @p size1 loud, with @p phase in the middle of its window.
    void found(double hz, double size1, double phase, bool closed)
    {
        std::size_t best = voices, spare = voices;
        double near = std::max(1.2 * fs / size, hz * 0.017), least = 1e9;
        for (std::size_t i = 0; i < voices; ++i) {
            const Partial& p = part[i];
            if (!p.on) { if (least > -1.0) spare = i, least = -1.0; continue; }
            if (p.missed > 0 && std::fabs(p.hz - hz) < near) near = std::fabs(p.hz - hz), best = i;
            if (p.held < least) spare = i, least = p.held;
        }
        const double ahead = phase + 2.0 * pi * hz * (size / 2) / fs;   // where it is by now, at the window's end
        if (best < voices) {
            Partial& p = part[best];
            const bool own = !p.leaving;
            p.missed = 0, p.live = size1;
            if (p.seen < 1000) ++p.seen;
            if (closed) return;
            const bool rises = size1 > p.held * 1.12;
            if (rises || p.leaving) {
                if (sinceOnset < static_cast<int>(0.15 * fs) && size1 > p.held * 1.3) struck = true;
                p.held = p.seen <= 3 || !own ? size1 : p.held + 0.7 * (size1 - p.held), p.era = era, p.leaving = false, p.young = 6;
            }
            else if (size1 > p.held) p.held = size1;
            if (p.young > 0) --p.young;
            // its pitch and phase from the string while that has most of it, and only then
            if (size1 > 0.3 * p.held) {
                p.hz += (p.seen < 6 ? 0.5 : 0.12) * (hz - p.hz);
                if (static_cast<double>(amp[best]) < 0.03 * p.held) c[best] = static_cast<float>(std::cos(0.5 * ahead)), s[best] = static_cast<float>(std::sin(0.5 * ahead));
                else p.pull = 0.35 * std::remainder(ahead - 2.0 * std::atan2(static_cast<double>(s[best]), static_cast<double>(c[best])), 2.0 * pi);
            }
            return;
        }
        if (closed || spare >= voices || (least >= 0.0 && least > size1)) return;
        Partial p;
        p.on = true, p.seen = 1, p.era = era, p.hz = hz, p.held = p.live = size1, p.young = 6;
        dice = dice * 1664525u + 1013904223u;
        p.place = static_cast<float>(dice >> 16) / 32768.0f - 1.0f;
        p.rate = 0.08 + 0.35 * static_cast<double>((dice >> 8) & 255u) / 255.0, p.wander = static_cast<double>(dice & 255u) / 40.0;
        part[spare] = p, amp[spare] = 0.0f, step[spare] = 0.0f;
        c[spare] = static_cast<float>(std::cos(0.5 * ahead)), s[spare] = static_cast<float>(std::sin(0.5 * ahead));
        if (sinceOnset < static_cast<int>(0.15 * fs)) struck = true;
    }

    double fs = 48000.0;
    int size = 4096, hop = 1024, at = 0, until = 1024, era = 0, sinceOnset = 0, sinceEra = 0;
    bool struck = false, sounding = false, glide = false;
    unsigned dice = 7;
    Transform transform;
    std::vector<float> line, bent, window, loud;
    std::vector<std::complex<float>> bins;
    std::array<Partial, voices> part{};
    std::array<float, voices> c{}, s{}, tc{}, ts{}, amp{}, step{}, left{}, right{}, below{}, above{};
    std::array<double, easedCount> aim{}, now{};
    Channel ch[2];
    double ease = 0, quickUp = 0, quickDown = 0, slowBoth = 0, shutting = 0, envUp = 0, envDown = 0, attack = 0, gate = 0, darkTo = 1, edgeTo = 1;
    double env = 0, gain = 1, quick = 0, slow = 0, open = 0, gated = 0;
    float inPeak = 0, outPeak = 0;
};

}  // namespace endless
