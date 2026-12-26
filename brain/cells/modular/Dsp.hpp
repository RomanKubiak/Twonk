#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

/// @file Dsp.hpp
/// @brief What the rack's modules are made of: fast exponentials and sines, one-pole filters, clipping at the rails,
///        doubling and halving the rate, the 90 degree network. Everything is in volts.
namespace rack {

constexpr double pi = 3.14159265358979323846;
constexpr double rail = 11.0;   ///< Where an op-amp on +-12 V stops, V.

/// @brief 2 to the @p x, within 2 parts in 10^7.
inline double exp2(double x)
{
    x = std::clamp(x, -60.0, 60.0);
    const double whole = std::floor(x);
    const double f = (x - whole - 0.5) * 0.69314718055994531;   // -0.35 to 0.35
    const double p = 1.4142135623730951 * (1.0 + f * (1.0 + f * (0.5 + f * (1.0 / 6 + f * (1.0 / 24 + f * (1.0 / 120 + f * (1.0 / 720)))))));
    const std::uint64_t bits = static_cast<std::uint64_t>(static_cast<std::int64_t>(whole) + 1023) << 52;
    double scale;
    std::memcpy(&scale, &bits, sizeof scale);
    return p * scale;
}
/// @brief tan(@p x) for 0 <= x < 1.5: a one-pole's gain from its frequency.
inline double tangent(double x)
{
    const double q = x * x;
    return x * (10395.0 + q * (-1260.0 + 21.0 * q)) / (10395.0 + q * (-4725.0 + q * (210.0 - q)));
}
/// @brief The sine of @p turns (whole turns taken off), its distortion under -120 dB.
inline double sine(double turns)
{
    double t = turns - std::floor(turns + 0.5);   // -0.5 to 0.5
    if (t > 0.25) t = 0.5 - t;
    else if (t < -0.25) t = -0.5 - t;
    const double x = t * 2.0 * pi, q = x * x;
    return x * (1.0 + q * (-1.0 / 6 + q * (1.0 / 120 + q * (-1.0 / 5040 + q * (1.0 / 362880 - q / 39916800)))));
}
/// @brief atan2 in degrees, within 0.01.
inline double degrees(double y, double x)
{
    const double ax = std::fabs(x), ay = std::fabs(y), big = std::max(ax, ay);
    if (big < 1e-9) return 0.0;
    const double r = std::min(ax, ay) / big, q = r * r;
    double a = r * (0.99997726 + q * (-0.33262347 + q * (0.19354346 + q * (-0.11643287 + q * (0.05265332 - 0.01172120 * q)))));
    if (ay > ax) a = pi / 2 - a;
    if (x < 0.0) a = pi - a;
    return (y < 0.0 ? -a : a) * (180.0 / pi);
}

/// @brief A one-pole filter that keeps its shape while its frequency moves (trapezoidal).
struct Pole {
    double s = 0.0;
    double low(double x, double g)
    {
        const double v = (x - s) * g / (1.0 + g), y = v + s;
        s = y + v;
        return y;
    }
    double high(double x, double g) { return x - low(x, g); }
};

/// @brief A two-pole low-pass, Butterworth: -12 dB/oct.
struct TwoPole {
    double a = 0.0, b = 0.0;
    double low(double x, double g)
    {
        constexpr double k = 1.4142135623730951;
        const double high = (x - (g + k) * a - b) / (1.0 + g * (g + k));
        const double band = g * high + a, y = g * band + b;
        a = g * high + band, b = g * band + y;
        return y;
    }
};

/// @brief Clipped at the rails. What the clipping takes away has its corners' aliases taken out (its integral,
///        differenced); what stays inside goes through untouched, the treble with it.
struct Clip {
    double x0 = 0.0, f0 = 0.0;
    static double excess(double x) { return x > rail ? rail - x : x < -rail ? -rail - x : 0.0; }
    static double integral(double x) { const double a = std::fabs(x) - rail; return a <= 0.0 ? 0.0 : -0.5 * a * a; }
    double operator()(double x)
    {
        const double f = integral(x), d = x - x0;
        const double y = std::fabs(d) > 1e-6 * (1.0 + std::fabs(x)) ? (f - f0) / d : excess(0.5 * (x + x0));
        x0 = x, f0 = f;
        return std::clamp(x + y, -rail, rail);
    }
};

/// @brief Half of a half-band filter: allpasses in a row, at the low rate.
struct Branch {
    std::array<double, 3> x{}, y{};
    double run(double in, const std::array<double, 3>& c)
    {
        for (std::size_t i = 0; i < c.size(); ++i) {
            const double out = x[i] + c[i] * (in - y[i]);
            x[i] = in, y[i] = out;
            in = out;
        }
        return in;
    }
};
constexpr std::array<double, 3> branchA{0.06029739095712437, 0.4125907203610563, 0.7727156537429234};
constexpr std::array<double, 3> branchB{0.21597144456092948, 0.6043586264658363, 0.9238861386532906};
/// @brief One sample in, two out at twice the rate; what lies past the old rate's half is 80 dB down.
struct Doubler {
    Branch a, b;
    void run(double in, double& first, double& second) { first = a.run(in, branchA), second = b.run(in, branchB); }
};
/// @brief Two in, one out.
struct Halver {
    Branch a, b;
    double run(double first, double second) { return 0.5 * (a.run(second, branchA) + b.run(first, branchB)); }
};

/// @brief A signal and itself a quarter turn later, 15 Hz to 20 kHz: Hutchins' twelve-pole "dome" network.
struct Dome {
    static constexpr std::array<double, 6> one{0.3609, 2.7412, 11.1573, 44.7581, 179.6242, 798.4578};
    static constexpr std::array<double, 6> two{1.2524, 5.5671, 22.3423, 89.6271, 364.7914, 2770.1114};
    std::array<double, 6> c1{}, c2{};
    std::array<std::array<double, 2>, 6> s1{}, s2{};
    void prepare(double rate)
    {
        for (std::size_t i = 0; i < 6; ++i) {
            const double w1 = one[i] * 15.0 * pi / rate, w2 = two[i] * 15.0 * pi / rate;
            c1[i] = (1.0 - w1) / (1.0 + w1), c2[i] = (1.0 - w2) / (1.0 + w2);
        }
    }
    static double pass(double x, const std::array<double, 6>& c, std::array<std::array<double, 2>, 6>& s)
    {
        for (std::size_t i = 0; i < 6; ++i) {
            const double y = c[i] * (x + s[i][1]) - s[i][0];
            s[i][0] = x, s[i][1] = y;
            x = y;
        }
        return x;
    }
    void run(double in, double& x, double& y) { y = pass(in, c1, s1), x = pass(in, c2, s2); }
    void clear() { s1 = {}, s2 = {}; }
};

}  // namespace rack
