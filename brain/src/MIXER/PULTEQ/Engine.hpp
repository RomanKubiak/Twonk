#pragma once

/// @file Engine.hpp
/// @brief PULTEQ's sound: the Pultec's network on each channel, or on middle and side, each with its own settings, then a
///        stage of tube. The network is pultec.dsp (Pult-EQ's, GPL-3.0), the tube Airwindows' Tube2 (MIT), as Pult-EQ has them.

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "Pultec.hpp"
#pragma GCC diagnostic pop

#include "cell/Halfband.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <memory>

namespace pulteq {

/// @brief One set of the front panel: its five knobs, 0..10, then its three switches.
enum Setting : int { boostLow, attenLow, boostHigh, attenHigh, bandwidth, lowHz, highHz, cutHz, settings };
constexpr int knobs = 5;
using Front = std::array<float, settings>;

/// @brief The names pultec.dsp has for them.
constexpr std::array<const char*, settings> dspNames{"boostlow", "attenlow", "boosthi", "attenhi", "adjust", "cpslow", "cpshi", "hicut"};
/// @brief A knob's 0..10 as pultec.dsp takes it: its end, and Pult-EQ's bend, which makes it even in decibels.
constexpr std::array<double, knobs> ends{20.0, 130.0, 93.0, 30.0, 150.0}, bends{0.8, 3.5, 5.0, 1.0, 4.0};
inline float bent(int k, float knob)
{
    return static_cast<float>(ends[static_cast<std::size_t>(k)] * std::pow(std::clamp(static_cast<double>(knob) / 10.0, 0.0, 1.0), 1.0 / bends[static_cast<std::size_t>(k)]));
}

/// @brief One channel's network. Knobs glide; a switch goes over from how it was in 10 ms.
class Channel {
public:
    Channel()
    {
        connect(net, places), connect(old, oldPlaces);
        begin(48000.0f);
    }
    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;

    void begin(float sampleRate)
    {
        rate = sampleRate;
        net.init(static_cast<int>(rate)), old.init(static_cast<int>(rate));
        still = false, fade = 0;
        now = goal;
        write();
    }
    void clear() { net.instanceClear(), old.instanceClear(), fade = 0, now = goal, write(); }
    void set(const Front& f)
    {
        if (f == goal) return;
        goal = f, still = false;
    }
    void process(float* x, unsigned frames)
    {
        for (unsigned at = 0; at < frames;) {
            const unsigned n = still ? frames - at : std::min(piece, frames - at);
            if (!still) glide(n);
            float *p = x + at, *to = p;   // it reads a sample before it writes it
            if (fade > 0) {
                std::array<float, piece> was{};
                const unsigned m = std::min(n, piece);
                float* w = was.data();
                old.compute(static_cast<int>(m), &p, &w);
                net.compute(static_cast<int>(m), &p, &to);
                for (unsigned i = 0; i < m; ++i, fade -= fade > 0) p[i] += (was[i] - p[i]) * static_cast<float>(fade) / static_cast<float>(fadeLength());
                if (fade == 0) still = now == goal;
                at += m;
                continue;
            }
            net.compute(static_cast<int>(n), &p, &to);
            at += n;
        }
    }
    /// @brief What a network set in some way does at each frequency, from its states' matrix.
    class Curve {
    public:
        /// @brief Take the network of @p f apart: what each state, and the input, does in one sample.
        void begin(const Front& f, float sampleRate)
        {
            rate = static_cast<double>(sampleRate);
            Pultec p;
            UI u;
            p.init(static_cast<int>(sampleRate));
            p.buildUserInterface(&u);
            for (std::size_t k = 0; k < static_cast<std::size_t>(settings); ++k) *u.of(dspNames[k]) = k < knobs ? bent(static_cast<int>(k), f[k]) : f[k];
            for (std::size_t c = 0; c <= order; ++c) {
                p.instanceClear();
                const std::array<double*, order> s{&p.fVec0[1], &p.fRec0[1], &p.fRec1[1], &p.fRec2[1], &p.fRec3[1], &p.fRec4[1]};
                float x = c == order ? 1.0f : 0.0f, y = 0.0f;
                if (c < order) *s[c] = 1.0;
                float *in = &x, *out = &y;
                p.compute(1, &in, &out);
                for (std::size_t r = 0; r < order; ++r) step[r][c] = *s[r];
                reads[c] = static_cast<double>(y);
            }
        }
        /// @brief Its gain at @p hz.
        double dB(double hz) const
        {
            using C = std::complex<double>;
            const C z = std::polar(1.0, 6.283185307179586 * hz / rate);
            std::array<std::array<C, order + 1>, order> m;
            for (std::size_t r = 0; r < order; ++r)
                for (std::size_t c = 0; c <= order; ++c) m[r][c] = c == order ? C(step[r][c]) : (r == c ? z : C(0.0)) - step[r][c];
            for (std::size_t k = 0; k < order; ++k) {   // Gauss
                std::size_t best = k;
                for (std::size_t r = k + 1; r < order; ++r)
                    if (std::abs(m[r][k]) > std::abs(m[best][k])) best = r;
                std::swap(m[k], m[best]);
                for (std::size_t r = 0; r < order; ++r) {
                    if (r == k) continue;
                    const C by = m[r][k] / m[k][k];
                    for (std::size_t c = k; c <= order; ++c) m[r][c] -= by * m[k][c];
                }
            }
            C y = reads[order];
            for (std::size_t k = 0; k < order; ++k) y += reads[k] * m[k][order] / m[k][k];
            return 20.0 * std::log10(std::abs(y) + 1e-12);
        }

    private:
        static constexpr std::size_t order = 6;
        std::array<std::array<double, order + 1>, order> step{};
        std::array<double, order + 1> reads{};
        double rate = 48000.0;
    };

private:
    static constexpr unsigned piece = 32;
    using Places = std::array<float*, settings>;
    static void connect(Pultec& p, Places& to)
    {
        UI u;
        p.init(48000);
        p.buildUserInterface(&u);
        for (std::size_t k = 0; k < to.size(); ++k) to[k] = u.of(dspNames[k]);
    }
    int fadeLength() const { return static_cast<int>(rate * 0.01f); }
    void write()
    {
        for (std::size_t k = 0; k < now.size(); ++k) *places[k] = k < knobs ? bent(static_cast<int>(k), now[k]) : now[k];
    }
    void glide(unsigned n)
    {
        if (now == goal && fade == 0) {
            still = true;
            return;
        }
        if (fade == 0 && !std::equal(now.begin() + knobs, now.end(), goal.begin() + knobs)) {
            old = net;   // its places are its own: only the values and the states move over
            std::copy(goal.begin() + knobs, goal.end(), now.begin() + knobs);
            fade = fadeLength();
        }
        const float by = 1.0f - std::exp(-static_cast<float>(n) / (0.015f * rate));
        for (std::size_t k = 0; k < knobs; ++k) {
            now[k] += (goal[k] - now[k]) * by;
            if (std::fabs(goal[k] - now[k]) < 0.002f) now[k] = goal[k];
        }
        write();
    }

    Pultec net, old;
    Places places{}, oldPlaces{};
    Front goal{}, now{};
    float rate = 48000.0f;
    bool still = false;
    int fade = 0;
};

/// @brief Airwindows' Tube2 (Copyright (c) 2016 airwindows, MIT licence), one channel, without its dither, at an input of
///        a half as Pult-EQ runs it; DRIVE 1..10 with the gain Pult-EQ takes back. It remembers nothing: the last sample
///        its "hysteresis" looks at stays zero in Pult-EQ's copy, so what it bends is the wave alone.
struct Tube {
    static double gain(int drive)
    {
        constexpr std::array<double, 10> back{-0.37, -0.45, -0.54, -0.66, -0.81, -1.02, -1.32, -1.79, -2.6, -4.15};
        return std::pow(10.0, back[static_cast<std::size_t>(std::clamp(drive, 1, 10) - 1)] / 20.0);
    }
    static double run(double x, int drive)
    {
        const int power = static_cast<int>(9.0 * (1.0 - 0.1 * (drive - 1))) + 1;
        const double asym = power, scaling = 1.0 / (power + 1), out = 1.0 + 1.0 / power;
        x = std::clamp(x * 0.5, -1.0, 1.0);
        // flatten bottom, point top
        x /= asym;
        const double sharpen = x < 0.0 ? 1.0 + std::sqrt(-x) : 1.0 - std::sqrt(x);
        x -= x * std::fabs(x) * sharpen * 0.25;
        x *= asym;
        // the more power, the wider the straight part of the wave
        double factor = x;
        for (int i = 0; i < power; ++i) factor *= x;
        if (power % 2 == 1 && x != 0.0) factor = factor / x * std::fabs(x);
        x = (x - factor * scaling) * out;
        // "hysteresis and spiky fuzz"
        const double slew = x < 0.0 ? 1.0 + std::sqrt(-x) * 0.5 : 1.0 - std::sqrt(x) * 0.5;
        x -= x * std::fabs(x) * slew * scaling;
        return std::clamp(x, -0.52, 0.52) * 1.923076923076923;
    }
};

}  // namespace pulteq
