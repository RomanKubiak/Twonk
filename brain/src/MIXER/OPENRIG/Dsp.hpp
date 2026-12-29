// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

/// @file Dsp.hpp
/// @brief The parts the OpenRig FX pedals are made of, ported to C++ from the Rust of
///        github.com/Siryu6/openrig-fx v0.4.0 (crates/orx-dsp; GPL-3.0-or-later, see README.md).
///
/// The arithmetic and its precision (float or double) are upstream's, line for line, so the pedals
/// can be held against upstream's own reference renders (test/test_openrig.cpp).
namespace orx {

constexpr double pi = 3.14159265358979323846;
constexpr double butterworth = 0.70710678118654752440;

inline float dbToGain(float db) { return std::exp(db * (2.30258509f / 20.0f)); }
/// @brief An audio-taper pot: the share of its resistance at rotation @p t, about 18 % half way.
inline float audioTaper(float t) { return (std::pow(20.0f, t) - 1.0f) / 19.0f; }
inline float flushTiny(float x) { return std::fabs(x) < 1e-30f ? 0.0f : x; }
/// @brief tan(pi f / fs), f kept under Nyquist.
inline double prewarp(double freq, double rate) { return std::tan(pi * std::clamp(freq, 1e-3, 0.4999 * rate) / rate); }

// --- filters ------------------------------------------------------------------------------------

/// @brief One-pole low and high pass (TPT).
class OnePole {
public:
    void set(double rate, double freq)
    {
        const double g = prewarp(freq, rate);
        gain = static_cast<float>(g / (1.0 + g));
    }
    void reset() { state = 0.0f; }
    float lowpass(float x)
    {
        const float v = (x - state) * gain, y = v + state;
        state = flushTiny(y + v);
        return y;
    }
    float highpass(float x) { return x - lowpass(x); }

private:
    float gain = 0.0f, state = 0.0f;
};

/// @brief A first-order high pass of a few hertz that takes a constant out exactly.
class DcBlocker {
public:
    void set(double rate, double freq)
    {
        const double p = std::exp(-2.0 * pi * freq / rate);
        pole = static_cast<float>(p);
        gain = static_cast<float>(0.5 * (1.0 + p));
    }
    void reset() { x1 = y1 = 0.0f; }
    float process(float x)
    {
        const float y = gain * (x - x1) + pole * y1;
        x1 = x;
        y1 = flushTiny(y);
        return y;
    }

private:
    float pole = 0.0f, gain = 0.0f, x1 = 0.0f, y1 = 0.0f;
};

/// @brief A trapezoidal state variable filter, as the two shelves DRIVE uses.
class Shelf {
public:
    void low(double rate, double freq, double db) { design(rate, freq, db, false); }
    void high(double rate, double freq, double db) { design(rate, freq, db, true); }
    void reset() { ic1 = ic2 = 0.0f; }
    float process(float v0)
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = flushTiny(2.0f * v1 - ic1);
        ic2 = flushTiny(2.0f * v2 - ic2);
        return m0 * v0 + m1 * v1 + m2 * v2;
    }

private:
    void design(double rate, double freq, double db, bool treble)
    {
        double g = prewarp(freq, rate);
        const double a = std::pow(10.0, std::clamp(db, -60.0, 60.0) / 40.0), k = 1.0 / butterworth;
        if (treble) {
            g *= std::sqrt(a);
            m0 = static_cast<float>(a * a);
            m1 = static_cast<float>(k * (1.0 - a) * a);
            m2 = static_cast<float>(1.0 - a * a);
        } else {
            g /= std::sqrt(a);
            m0 = 1.0f;
            m1 = static_cast<float>(k * (a - 1.0));
            m2 = static_cast<float>(a * a - 1.0);
        }
        const double c1 = 1.0 / (1.0 + g * (g + k)), c2 = g * c1;
        a1 = static_cast<float>(c1);
        a2 = static_cast<float>(c2);
        a3 = static_cast<float>(g * c2);
    }
    float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, m0 = 1.0f, m1 = 0.0f, m2 = 0.0f;
    float ic1 = 0.0f, ic2 = 0.0f;
};

// --- oversampling -------------------------------------------------------------------------------

/// @brief One 2x stage up and down: a half-band elliptic low pass of two all-pass chains (after
///        L. de Soras' HIIR). Minimum-phase-like, so there is no latency to speak of.
class Stage2x {
public:
    /// @brief The first stage (about 100 dB, flat to 19.2 kHz at 48 kHz), or a later, cheaper one.
    void design(bool steep);
    void reset() { up = State{}, down = State{}; }
    std::array<float, 2> upsample(float x)
    {
        float a = x, b = x;
        run(up, a, b);
        return {a, b};
    }
    float downsample(const std::array<float, 2>& x)
    {
        float a = x[1], b = x[0];
        run(down, a, b);
        return 0.5f * (a + b);
    }

private:
    static constexpr std::size_t most = 12;
    struct State {
        std::array<float, most> x{}, y{};
    };
    void run(State& s, float& a, float& b) const   // the even coefficients filter a, the odd b
    {
        for (std::size_t i = 0; i + 1 < most && i < count; i += 2) {
            const float ta = (a - s.y[i]) * coef[i] + s.x[i];
            s.x[i] = a;
            s.y[i] = a = ta;
            const float tb = (b - s.y[i + 1]) * coef[i + 1] + s.x[i + 1];
            s.x[i + 1] = b;
            s.y[i + 1] = b = tb;
        }
    }
    std::array<float, most> coef{};
    std::size_t count = 0;   ///< always even
    State up, down;
};

// --- circuits -----------------------------------------------------------------------------------

/// @brief A capacitor as its trapezoidal companion: a conductance 2C/T and a current source.
struct Capacitor {
    double v = 0.0, i = 0.0;
    double source(double g) const { return g * v + i; }
    /// @brief The equivalent source in series with the companion's resistance @p r.
    double seriesSource(double r) const { return v + i * r; }
    void update(double to, double g, double src)
    {
        i = g * to - src;
        v = to;
    }
};

struct Diode {
    double is, nvt;   ///< saturation current (A), emission coefficient times the thermal voltage (V)
};
constexpr double thermalVoltage = 25.85e-3;
constexpr Diode silicon{2.52e-9, 1.752 * thermalVoltage};   ///< 1N914 / 1N4148
constexpr Diode led{2.0e-19, 1.8 * thermalVoltage};         ///< a red one

/// @brief Antiparallel diodes, @p forward and @p reverse (1 or 2) of them in series each way.
class DiodePair {
public:
    explicit DiodePair(Diode d = silicon, int forward = 1, int reverse = 1)
        : is(d.is), fwd(forward), rev(reverse), scale(1.0 / (forward * reverse * d.nvt)), a(forward * d.nvt), b(reverse * d.nvt)
    {
    }
    /// @brief Solves g v + current(v) = rhs from @p guess: Newton's method, kept in a bracket.
    double solve(double g, double rhs, double guess) const;

private:
    double is;
    int fwd, rev;
    double scale, a, b;
};

// --- shaping ------------------------------------------------------------------------------------

/// @brief First-order antiderivative anti-aliasing of a curve (Curve::eval, Curve::integral): the
///        mean of the curve over the line from the last sample to this one.
class Adaa {
public:
    template <class Curve>
    void prime(float x)
    {
        x1 = static_cast<double>(x);
        f1 = Curve::integral(x1);
    }
    template <class Curve>
    float process(float in)
    {
        const double x = static_cast<double>(in), f = Curve::integral(x), dx = x - x1;
        const double y = std::fabs(dx) > 1e-6 ? (f - f1) / dx : Curve::eval(0.5 * (x + x1));
        x1 = x;
        f1 = f;
        return static_cast<float>(y);
    }

private:
    double x1 = 0.0, f1 = 0.0;
};

// --- control values -----------------------------------------------------------------------------

/// @brief A value that takes a set time to reach a new target, in a line (or a constant ratio).
class Smoother {
public:
    void prepare(float ms, float rate, bool byRatio = false)
    {
        length = static_cast<std::uint32_t>(std::max(1.0f, std::round(ms * 0.001f * rate)));
        ratio = byRatio;
    }
    void reset(float v)
    {
        current = target = v;
        remaining = 0;
    }
    void to(float v)
    {
        if (v == target) return;
        target = v;
        remaining = length;
        step = ratio ? std::exp(std::log(target / current) / static_cast<float>(length)) : (target - current) / static_cast<float>(length);
    }
    float next()
    {
        if (remaining > 0) {
            --remaining;
            current = remaining == 0 ? target : ratio ? current * step : current + step;
        }
        return current;
    }
    float skip(std::uint32_t n)
    {
        for (std::uint32_t i = 0; i < n && remaining > 0; ++i) next();
        return current;
    }
    bool settled() const { return remaining == 0; }

private:
    float current = 0.0f, target = 0.0f, step = 0.0f;
    std::uint32_t remaining = 0, length = 1;
    bool ratio = false;
};

}  // namespace orx
