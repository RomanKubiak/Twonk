// SPDX-License-Identifier: GPL-3.0-or-later
#include "Dsp.hpp"

/// @file Dsp.cpp
/// @brief The half-band filters' design and the diodes' solver (see Dsp.hpp).
namespace orx {

void Stage2x::design(bool steep)
{
    // Valenzuela and Constantinides' elliptic half-band, as the HIIR library works it out
    count = steep ? 12 : 6;
    const double transition = steep ? 0.0436 : 0.13;
    double k = std::tan((1.0 - transition * 2.0) * pi / 4.0);
    k *= k;
    const double root = std::pow(1.0 - k * k, 0.25);
    const double e = 0.5 * (1.0 - root) / (1.0 + root), e4 = e * e * e * e;
    const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
    const double order = 2.0 * static_cast<double>(count) + 1.0;
    coef = {};
    for (std::size_t index = 0; index < count; ++index) {
        const double c = static_cast<double>(index) + 1.0;
        double num = 0.0, den = 0.5;
        for (int i = 0; i < 64; ++i) {
            const double term = std::pow(q, i * (i + 1.0)) * std::sin((2.0 * i + 1.0) * c * pi / order);
            num += i % 2 ? -term : term;
            if (std::fabs(term) < 1e-100) break;
        }
        for (int i = 1; i < 64; ++i) {
            const double term = std::pow(q, static_cast<double>(i) * i) * std::cos(2.0 * i * c * pi / order);
            den += i % 2 ? -term : term;
            if (std::fabs(term) < 1e-100) break;
        }
        const double ww = num * std::pow(q, 0.25) / den, sq = ww * ww;
        const double x = std::sqrt((1.0 - sq * k) * (1.0 - sq / k)) / (1.0 + sq);
        coef[index] = static_cast<float>((1.0 - x) / (1.0 + x));
    }
    reset();
}

double DiodePair::solve(double g, double rhs, double guess) const
{
    // the left side only rises, so every evaluation narrows a bracket of the root, from 0 to where
    // the conductance alone would carry rhs; a step that leaves it bisects instead
    double lo = rhs >= 0.0 ? 0.0 : rhs / g, hi = rhs >= 0.0 ? rhs / g : 0.0;
    bool tight = false;
    double v = std::clamp(guess, lo, hi);
    for (int n = 0; n < 60; ++n) {
        const double q = std::exp(v * scale);   // one exponential gives both directions
        const double ea = rev == 2 ? q * q : q, eb = 1.0 / (fwd == 2 ? q * q : q);
        const double i = is * (ea - eb), di = is * scale * (rev * ea + fwd * eb);
        const double f = g * v + i - rhs;
        (f > 0.0 ? hi : lo) = v;
        double next = v - f / (g + di);
        // a long step, or diodes carrying far more than the whole current, first tightens the
        // bracket to where the diodes alone would carry rhs (there the exponentials stay finite)
        const bool far = std::fabs(next - v) > 0.1 || std::fabs(i) > 2.0 * std::fabs(rhs);
        if (!tight && (far || !(next >= lo && next <= hi))) {
            tight = true;
            if (rhs >= 0.0) hi = std::min(hi, a * std::log1p(rhs / is));
            else lo = std::max(lo, -b * std::log1p(-rhs / is));
        }
        if (!(next >= lo && next <= hi)) next = 0.5 * (lo + hi);
        if (std::fabs(next - v) < 1e-6) return next;
        v = next;
    }
    return v;
}

}  // namespace orx
