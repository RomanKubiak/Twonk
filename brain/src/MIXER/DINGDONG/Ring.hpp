#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

/// @file Ring.hpp
/// @brief The dingdong board's diode ring as a circuit: two OEP A262A6E transformers, four diodes, the carrier in at one
///        centre tap and out at the other, with the null trimmer.
///
/// The board is the project dingdong's (DESIGN.md, gen.py), its part numbers are used here. Each sample solves the ring's
/// three loop currents (Newton from the last sample's; the diodes' curves come from a table): what the carrier puts
/// through the centre taps, what the signal puts across T1 and what goes round T2. The transformers have their windings'
/// resistance and a core: 125 mH a winding until it saturates, at 7.7 V of 300 Hz, so lows get thick and then give way.
namespace ding {

/// @brief A diode with its series resistance: the current at a voltage, from a table.
class Diode {
public:
    /// @brief @p is amperes back, @p n the emission coefficient, @p rs ohms.
    Diode(double is, double n, double rs) : slope(1.0 / rs)
    {
        const double vt = n * 0.02585;
        double i = 0;
        for (int k = half; k <= count; ++k) i = table[static_cast<std::size_t>(k)] = solve(at(k), is, vt, rs, i);
        for (int k = half - 1; k >= 0; --k) table[static_cast<std::size_t>(k)] = is * (std::exp(at(k) / vt) - 1.0);
    }
    /// @brief The current at @p u volts; its slope there into @p g.
    double run(double u, double& g) const
    {
        const double x = (u + span) * (count / (2.0 * span));
        if (x >= count) return g = slope, table[count] + (u - span) * slope;
        if (x <= 0) return g = 1e-9, table[0] + (u + span) * 1e-9;
        const auto k = static_cast<std::size_t>(x);
        const double step = table[k + 1] - table[k];
        g = step * (count / (2.0 * span));
        return table[k] + step * (x - static_cast<double>(k));
    }

private:
    static constexpr int count = 4096, half = count / 2;
    static constexpr double span = 2.0;
    static double at(int k) { return -span + 2.0 * span * k / count; }
    static double solve(double u, double is, double vt, double rs, double i)   // i = is (exp((u - rs i) / vt) - 1), in its logarithm
    {
        double v = std::min(u, vt * std::log(i / is + 1.0) + 0.001);
        for (int k = 0; k < 60; ++k) {
            const double e = is * std::exp(v / vt), f = (u - v) / rs - (e - is), step = f / (1.0 / rs + e / vt);
            v += std::clamp(step, -vt, vt);
            if (std::fabs(step) < 1e-12) break;
        }
        return (u - v) / rs;
    }
    double slope;
    std::array<double, count + 1> table{};
};

/// @brief The diodes one can solder in, as the design notes list them.
inline const Diode& diodes(int kind)
{
    static const std::array<Diode, 3> all{Diode{2.6e-6, 1.6, 7.0}, Diode{2.0e-7, 1.05, 6.0}, Diode{2.5e-9, 1.75, 0.6}};   // 1N34A (sim.py's), BAT46, 1N4148
    return all[static_cast<std::size_t>(std::clamp(kind, 0, 2))];
}

/// @brief One ring and its transformers.
class Ring {
public:
    void prepare(double rate) { dt = 1.0 / rate, rest(); }
    void rest() { x = y = z = x0 = y0 = z0 = px0 = py0 = pz0 = flux1 = flux2 = c3 = c4 = im1 = im2 = 0; }
    /// @brief The trimmer RV3, 0..1 (0.5: its middle).
    void trim(double null) { rc = 15.0 + 100.0 * null, rd = 115.0 - 100.0 * null; }
    /// @brief How unlike the four diodes are, 0..1: at 1, 20 % up and down.
    void match(double apart) { unlike = {1.0 + 0.2 * apart, 1.0 - 0.07 * apart, 1.0 + 0.05 * apart, 1.0 - 0.2 * apart}; }
    /// @brief A sample: @p signal and @p carrier volts at U1's outputs. @return the volts across R5.
    double run(const Diode& diode, double signal, double carrier)
    {
        const double es = signal - c3 - rp * im1, ec = carrier - c4, v2 = -load * im2;   // what is there with no current in the ring
        const double a0 = ec + 0.5 * es, b0 = ec - 0.5 * es, c0 = 0.5 * v2;
        const double ax = -(r4 + 10.0), ay = -(0.25 * rp + 10.0), cz = 0.25 * load + 0.5 * rc, dz = 0.25 * load + 0.5 * rd;
        x = 2.0 * x0 - px0, y = 2.0 * y0 - py0, z = 2.0 * z0 - pz0;   // from where they were going
        for (int turn = 0; turn < 24; ++turn) {
            const double a = a0 + ax * x + ay * y, b = b0 + ax * x - ay * y;
            const double c = c0 + 0.5 * rc * x + cz * z, d = -c0 + 0.5 * rd * x - dz * z;
            double g1 = 0, g2 = 0, g3 = 0, g4 = 0;
            const double i1 = unlike[0] * diode.run(a - c, g1), i2 = unlike[1] * diode.run(c - b, g2);
            const double i3 = unlike[2] * diode.run(b - d, g3), i4 = unlike[3] * diode.run(d - a, g4);
            g1 *= unlike[0], g2 *= unlike[1], g3 *= unlike[2], g4 *= unlike[3];
            const double fx = x - (i1 - i2 + i3 - i4), fy = y - (i1 + i2 - i3 - i4), fz = z - (i1 - i2 - i3 + i4);
            // how each diode's current moves with x, y and z
            const double px = ax - 0.5 * rc, qx = ax - 0.5 * rd;
            const double x1 = g1 * px, x2 = -g2 * px, x3 = g3 * qx, x4 = -g4 * qx;
            const double y1 = g1 * ay, y2 = g2 * ay, y3 = -g3 * ay, y4 = -g4 * ay;
            const double z1 = -g1 * cz, z2 = g2 * cz, z3 = g3 * dz, z4 = -g4 * dz;
            const double m00 = 1 - (x1 - x2 + x3 - x4), m01 = -(y1 - y2 + y3 - y4), m02 = -(z1 - z2 + z3 - z4);
            const double m10 = -(x1 + x2 - x3 - x4), m11 = 1 - (y1 + y2 - y3 - y4), m12 = -(z1 + z2 - z3 - z4);
            const double m20 = -(x1 - x2 - x3 + x4), m21 = -(y1 - y2 - y3 + y4), m22 = 1 - (z1 - z2 - z3 + z4);
            const double k0 = m11 * m22 - m12 * m21, k1 = m12 * m20 - m10 * m22, k2 = m10 * m21 - m11 * m20;
            const double by = 1.0 / (m00 * k0 + m01 * k1 + m02 * k2);
            const double sx = by * (fx * k0 + fy * (m02 * m21 - m01 * m22) + fz * (m01 * m12 - m02 * m11));
            const double sy = by * (fx * k1 + fy * (m00 * m22 - m02 * m20) + fz * (m02 * m10 - m00 * m12));
            const double sz = by * (fx * k2 + fy * (m01 * m20 - m00 * m21) + fz * (m00 * m11 - m01 * m10));
            const double ease = turn < 8 ? 1.0 : 0.5;   // should it step to and fro between two bends
            x -= ease * sx, y -= ease * sy, z -= ease * sz;
            if (std::fabs(sx) + std::fabs(sy) + std::fabs(sz) < 2e-6) break;   // what is left is its square, as it were
        }
        px0 = std::exchange(x0, x), py0 = std::exchange(y0, y), pz0 = std::exchange(z0, z);
        // the cores and the capacitors, for the next sample
        const double e1 = es - 0.5 * rp * y, out2 = load * (0.5 * z - im2);
        c3 += (0.5 * y + im1) * dt / 10.0e-6, c4 += x * dt / 10.0e-6;
        flux1 = core(flux1 + e1 * dt, im1), flux2 = core(flux2 + out2 * dt, im2);
        return out2 * (560.0 / load);
    }
    double core1() const { return flux1 / full; }   ///< T1's core: 1 where it begins to saturate
    double core2() const { return flux2 / full; }
    double through(int which) const   ///< the current in a diode pair, amperes: 0 D1 and D3, 1 D2 and D4, as shown on the panel
    {
        return std::max(0.0, which == 0 ? x : -x);
    }

private:
    static double core(double flux, double& current)
    {
        flux = std::clamp(flux, -1.6 * full, 1.6 * full);
        const double s = flux / full, s2 = s * s, s4 = s2 * s2;
        current = flux / 0.5 * (1.0 + s4 * s4);   // two windings of 125 mH in series: 0.5 H
        return flux;
    }
    static constexpr double rp = 130.0, r4 = 220.0, load = 600.0;   ///< R3 and T1's primary; R4; R5 and T2's secondary
    static constexpr double full = 5.8e-3;   ///< volt-seconds: 7.7 V rms at 300 Hz
    double dt = 1.0 / 192000.0, x = 0, y = 0, z = 0, rc = 65, rd = 65;
    double x0 = 0, y0 = 0, z0 = 0, px0 = 0, py0 = 0, pz0 = 0;   ///< the last sample's and the one's before
    double flux1 = 0, flux2 = 0, im1 = 0, im2 = 0, c3 = 0, c4 = 0;
    std::array<double, 4> unlike{1, 1, 1, 1};
};

}  // namespace ding
