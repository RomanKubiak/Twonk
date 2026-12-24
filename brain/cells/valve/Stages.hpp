#pragma once

/// @file Stages.hpp
/// @brief The valve synth's circuits (scripture/brain/cells/valve.md has their drawings and parts):
///  - @ref Pair: two tubes with their cathodes joined on a transistor's current: the VCA, the ring modulator, the
///    pulse, the sub's sine, the resonance. Nothing in it remembers, so it is solved once for every input and
///    current and read back from a table.
///  - @ref Ladder: four stages of two cathode followers each, a transistor's current under every one and a capacitor
///    between the two: the current sets what the cathodes look like to the capacitor, so the cutoff.
///  - @ref Stage: one tube with a plate resistor: a triode oscillator's output, the ring modulator's amplifier.
#include <array>
#include <vector>

#include "Tube.hpp"

namespace valve {

/// @brief The parts around a tube, as they are made for it.
struct Parts {
    double supply = 150.0, screen = -1.0;   ///< volts (the screen under 0: tied to the plate)
    double current = 1e-3;                  ///< the most each tube passes, amps
    double load = 47e3;                     ///< the plate's resistor, ohms
    double swing = 1.0;                     ///< volts at the grids for a signal of 1
    double cap = 10e-9;                     ///< the ladder's, or a triode oscillator's, farads
};

/// @brief The nearest value one can buy (E12).
inline double e12(double x)
{
    static constexpr double row[] = {1.0, 1.2, 1.5, 1.8, 2.2, 2.7, 3.3, 3.9, 4.7, 5.6, 6.8, 8.2, 10.0};
    const double ten = std::pow(10.0, std::floor(std::log10(x)));
    double best = row[0];
    for (const double r : row)
        if (std::fabs(std::log(x / ten / r)) < std::fabs(std::log(x / ten / best))) best = r;
    return best * ten;
}

/// @brief The plate's voltage and current over @p load, the cathode at @p vk.
struct Plate { double volts, amps, cathode; };
inline Plate plateOf(const Tube& t, const Parts& p, double vgk, double vk, double start)
{
    double v = std::clamp(start, vk, p.supply);
    Tube::Point at{};
    const double vs = p.screen < 0.0 ? -1.0 : std::max(0.0, p.screen - vk);
    double low = vk, high = p.supply;   // it is between these: more volts, more current
    for (int i = 0; i < 60; ++i) {
        at = t.at(vgk, v - vk, vs);
        const double f = v - p.supply + p.load * at.p;
        (f > 0.0 ? high : low) = v;
        double to = v - f / (1.0 + p.load * at.pp);
        if (!(to > low && to < high)) to = 0.5 * (low + high);
        const double moved = to - v;
        v = to;
        if (std::fabs(moved) < 1e-7) break;
    }
    return {v, (p.supply - v) / p.load, at.k};
}

/// @brief Two tubes on one tail. @ref at: the difference of the plates, 1 when one tube has all of the full current,
///        for a difference of the grids and the square root of the tail's share of its full current.
class Pair {
public:
    static constexpr int across = 257, up = 33;
    void make(const Tube& t, const Parts& p, double mismatch = 0.03)
    {
        parts = p;
        const double full = 2.0 * p.current, whole = p.load * full;
        reach = 4.5 * p.swing;
        std::array<double, 2> plates{};
        const auto solve = [&](double x, double amps) {   // the cathodes' voltage where both together pass it
            double low = -0.1 * p.supply, high = 60.0, flow = 1.0, fhigh = -amps, vk = 0.0;
            Plate a{}, b{};
            for (int i = 0; i < 60 && high - low > 1e-7; ++i) {   // halves, then secants that keep it between
                vk = i < 8 ? 0.5 * (low + high) : std::clamp((low * fhigh - high * flow) / (fhigh - flow), low + 1e-3 * (high - low), high - 1e-3 * (high - low));
                a = plateOf(t, p, 0.5 * x - vk, vk, a.volts != 0.0 ? a.volts : p.supply);
                b = plateOf(t, p, -0.5 * x - vk, vk, b.volts != 0.0 ? b.volts : p.supply);
                const double f = a.cathode + (1.0 - mismatch) * b.cathode - amps;
                if (!std::isfinite(f)) { low = vk, a = b = {}; continue; }   // grids so far over the cathodes that no number is left
                if (std::fabs(f) < 1e-7 * amps) break;
                if (f > 0.0) low = vk, flow = f, fhigh *= i < 8 ? 1.0 : 0.5;
                else high = vk, fhigh = f, flow *= i < 8 ? 1.0 : 0.5;
            }
            plates = {a.amps, (1.0 - mismatch) * b.amps};
            return vk;
        };
        rest = -solve(0.0, full);
        most = plates[0];
        table.assign(static_cast<std::size_t>(across * up), 0.0f);
        for (int j = 1; j < up; ++j)
            for (int i = 0; i < across; ++i) {
                const double y = static_cast<double>(j) / (up - 1), u = 2.0 * i / (across - 1) - 1.0;
                solve(reach * u, full * y * y);
                table[static_cast<std::size_t>(j * across + i)] = static_cast<float>(p.load * (plates[0] - plates[1]) / whole);
            }
        const double d = 0.02 * reach;
        gain = (at(static_cast<float>(d), 1.0f) - at(static_cast<float>(-d), 1.0f)) / (2.0 * d);
        null = static_cast<float>(-0.85 * at(0.0f, 1.0f) / std::max(gain, 1e-9));
    }
    float at(float x, float y) const
    {
        const float u = (std::clamp(x / static_cast<float>(reach), -1.0f, 1.0f) + 1.0f) * 0.5f * (across - 1);
        const float w = std::clamp(y, 0.0f, 1.0f) * (up - 1);
        const int i = std::min(static_cast<int>(u), across - 2), j = std::min(static_cast<int>(w), up - 2);
        const float a = u - static_cast<float>(i), b = w - static_cast<float>(j);
        const auto row = [&](int k) {
            const float* t = &table[static_cast<std::size_t>(k * across + i)];
            const float before = i > 0 ? t[-1] : 2.0f * t[0] - t[1], after = i < across - 2 ? t[2] : 2.0f * t[1] - t[0];
            return t[0] + 0.5f * a * (t[1] - before + a * (2.0f * before - 5.0f * t[0] + 4.0f * t[1] - after + a * (3.0f * (t[0] - t[1]) + after - before)));
        };
        const float low = row(j), high = row(j + 1);
        return low + b * (high - low);
    }
    /// @brief How far a triangle of 1 has to drive it to come out as near a sine as it can, in swings.
    float sineDrive() const
    {
        float best = 1.0f, least = 1e9f;
        for (float drive = 0.5f; drive < 4.4f; drive += 0.03f) {
            std::array<float, 8> h{};
            for (int i = 0; i < 256; ++i) {
                const float t = (static_cast<float>(i) + 0.5f) / 256.0f, w = t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t;
                const float y = at(w * drive * static_cast<float>(parts.swing), 1.0f);
                for (int k = 1; k < 8; ++k) h[static_cast<std::size_t>(k)] += y * std::cos(6.2831853f * static_cast<float>(k) * t);
            }
            float others = 0.0f;
            for (int k = 2; k < 8; ++k) others += h[static_cast<std::size_t>(k)] * h[static_cast<std::size_t>(k)];
            if (const float bad = others / std::max(h[1] * h[1], 1e-12f); bad < least) least = bad, best = drive;
        }
        return best;
    }
    Parts parts;
    double reach = 1.0;    ///< volts between the grids at the table's ends
    double gain = 1.0;     ///< for a small signal, at the full current, a volt
    float null = 0.0f;     ///< the trimmer, turned as well as a hand does it: volts that make two unlike tubes equal
    double rest = 0.0;     ///< a grid's bias at the full current
    double most = 0.0;     ///< a plate's current there

private:
    std::vector<float> table;
};

/// @brief One tube, its grid on a stopper, its cathode on a battery (a resistor with a large capacitor).
class Stage {
public:
    static constexpr int points = 257;
    void make(const Tube& t, const Parts& p)
    {
        const double bias = std::max(0.0, -t.bias(0.5 * p.current, 0.6 * p.supply, p.screen));
        const double tilt = std::min(0.0, -t.bias(0.5 * p.current, 0.6 * p.supply, p.screen));   // a grid that rests over its cathode
        double last = p.supply;
        std::array<double, points> v{};
        for (int i = 0; i < points; ++i) {
            const double in = p.swing * reach * (2.0 * i / (points - 1) - 1.0);
            double vg = in - bias - tilt;
            if (vg > 0.0 && tilt == 0.0) vg = vg / (1.0 + 0.6 * vg / p.swing);   // the grid takes current through its stopper
            last = plateOf(t, p, vg, 0.0, last).volts;
            v[static_cast<std::size_t>(i)] = -last;
        }
        const double middle = v[points / 2];
        const double slope = (v[points / 2 + 4] - v[points / 2 - 4]) / (8.0 * 2.0 * reach / (points - 1));
        for (int i = 0; i < points; ++i) table[static_cast<std::size_t>(i)] = static_cast<float>((v[static_cast<std::size_t>(i)] - middle) / std::max(slope, 1e-9));
    }
    /// @brief 1 in, about 1 out: bent as the tube bends it.
    float at(float x) const
    {
        const float u = (std::clamp(x / static_cast<float>(reach), -1.0f, 1.0f) + 1.0f) * 0.5f * (points - 1);
        const int i = std::min(static_cast<int>(u), points - 2);
        const float a = u - static_cast<float>(i);
        return table[static_cast<std::size_t>(i)] + a * (table[static_cast<std::size_t>(i + 1)] - table[static_cast<std::size_t>(i)]);
    }

private:
    static constexpr double reach = 3.0;
    std::array<float, points> table{};
};

/// @brief An op-amp with some gain around it, a sample at a time.
class Amplifier {
public:
    static constexpr double volts = 5.0;   ///< for a signal of 1
    void set(const OpAmp& o, double gain, double dt)
    {
        follow = 1.0 - std::exp(-2.0 * ms::pi * o.bandwidth / gain * dt);
        most = o.slew * dt, gap = 0.5 * o.crossover, high = o.high, low = o.low;
    }
    float next(float in)
    {
        const double want = std::clamp(static_cast<double>(in) * volts, low, high);
        // its output stage has to be driven over the gap before the other half conducts
        const double drive = want + (want > 0.0 ? gap : -gap);
        inside += std::clamp(follow * (drive - inside), -most, most);
        const double out = inside > gap ? inside - gap : inside < -gap ? inside + gap : 0.0;
        return static_cast<float>(out / volts);
    }

private:
    double follow = 1.0, most = 1e9, gap = 0.0, high = 13.5, low = -13.5, inside = 0.0;
};

/// @brief Four diodes in a ring between two centre-tapped windings, the carrier between the taps: solved for every
///        signal and carrier, and read back. A chip that multiplies is put in the same table.
class Ring {
public:
    static constexpr int size = 193;
    static constexpr double signal = 1.0, carrier = 2.0;   ///< volts for 1, at the ring of diodes
    void diodes(const Diode& d, double mismatch = 0.02)
    {
        constexpr double source = 600.0, tap = 300.0, load = 2200.0;
        for (int j = 0; j < size; ++j) {
            std::array<double, 3> x{};   // the input's tap, half its winding's volts, half the output's
            for (int pass = 0; pass < 2; ++pass)   // from the middle outwards both ways, each from the last
                for (int i = pass ? size / 2 : size / 2 + 1; pass ? i >= 0 : i < size; pass ? --i : ++i) {
                    if (i == size / 2 || i == size / 2 + 1) x = {};
                    const double vin = reach * signal * axis(i), vc = reach * carrier * axis(j);
                    solve(d, mismatch, vin, vc, source, tap, load, x);
                    table[at(j, i)] = static_cast<float>(2.0 * x[2] / signal);
                }
        }
        level();
    }
    void chip(const Multiplier& m)
    {
        for (int j = 0; j < size; ++j)
            for (int i = 0; i < size; ++i) {
                const double x = 5.0 * reach * axis(i), c = 5.0 * reach * axis(j);   // volts: the chips stand at +-15 V
                const double a = m.signal * std::tanh(x / m.signal) / 5.0, b = std::tanh(c / m.carrier) / std::tanh(5.0 / m.carrier);
                table[at(j, i)] = static_cast<float>(a * b + m.leakSignal * a + m.leakCarrier * b);
            }
        level();
    }
    float next(float x, float c) const
    {
        const auto along = [](float v) {
            return (std::clamp(v / static_cast<float>(reach), -1.0f, 1.0f) + 1.0f) * 0.5f * (size - 1);
        };
        const float u = along(x), w = along(c);
        const int i = std::min(static_cast<int>(u), size - 2), j = std::min(static_cast<int>(w), size - 2);
        const float a = u - static_cast<float>(i), b = w - static_cast<float>(j);
        const float* t = &table[at(j, i)];
        return makeup * ((1.0f - b) * (t[0] + a * (t[1] - t[0])) + b * (t[size] + a * (t[size + 1] - t[size])));
    }

private:
    static constexpr double reach = 2.0;
    static double axis(int i) { return 2.0 * i / (size - 1) - 1.0; }
    static std::size_t at(int j, int i) { return static_cast<std::size_t>(j * size + i); }
    void level()
    {
        makeup = 1.0f;
        const float full = std::max({std::fabs(next(0.8f, 1.0f)), std::fabs(next(0.8f, -1.0f)), 0.02f});
        makeup = 0.8f / full;
    }
    static void solve(const Diode& d, double mismatch, double vin, double vc, double rs, double rt, double rl, std::array<double, 3>& x)
    {
        for (int n = 0; n < 200; ++n) {
            const double a = x[0] + x[1], b = x[0] - x[1], c = x[2], e = -x[2];
            double i1, i2, i3, i4, g1, g2, g3, g4;
            d.at(a - c, i1, g1), d.at(c - b, i2, g2), d.at(b - e, i3, g3), d.at(e - a, i4, g4);
            i1 *= 1.0 + mismatch, g1 *= 1.0 + mismatch;
            const double f[3] = {i1 + i3 - i2 - i4 - (vc - x[0]) / rt, 0.5 * ((i1 - i4) - (i3 - i2)) - (0.5 * vin - x[1]) / rs, x[2] / rl - 0.5 * ((i1 - i2) - (i3 - i4))};
            double m[3][4] = {{g1 + g3 + g2 + g4 + 1.0 / rt, g1 - g3 - g2 + g4, -g1 + g3 - g2 + g4, -f[0]},
                              {0.5 * (g1 + g4 - g3 - g2), 0.5 * (g1 + g4 + g3 + g2) + 1.0 / rs, 0.5 * (-g1 + g4 - g3 + g2), -f[1]},
                              {-0.5 * (g1 + g2 - g3 - g4), -0.5 * (g1 - g2 + g3 - g4), 1.0 / rl + 0.5 * (g1 + g2 + g3 + g4), -f[2]}};
            for (int p = 0; p < 3; ++p) {
                int best = p;
                for (int r = p + 1; r < 3; ++r) if (std::fabs(m[r][p]) > std::fabs(m[best][p])) best = r;
                std::swap(m[p], m[best]);
                for (int r = 0; r < 3; ++r) {
                    if (r == p) continue;
                    const double q = m[r][p] / m[p][p];
                    for (int k = p; k < 4; ++k) m[r][k] -= q * m[p][k];
                }
            }
            double big = 0.0;
            double step[3];
            for (int p = 0; p < 3; ++p) step[p] = m[p][3] / m[p][p], big = std::max(big, std::fabs(step[p]));
            const double damp = big > 0.1 ? 0.1 / big : 1.0;
            for (int p = 0; p < 3; ++p) x[static_cast<std::size_t>(p)] += damp * step[p];
            if (big < 1e-9) break;
        }
    }
    std::array<float, size * size> table{};
    float makeup = 1.0f;
};

/// @brief A transformer: no direct current, less of the lowest as its core fills, none of the highest.
class Iron {
public:
    void set(const Transformer& t, double dt_)
    {
        dt = dt_, wire = t.low <= 0.0;
        most = t.full * 1.414 / (2.0 * ms::pi * 50.0);
        pull = 2.0 * ms::pi * t.low;
        follow = t.high <= 0.0 ? 1.0 : 1.0 - std::exp(-2.0 * ms::pi * t.high * dt);
    }
    float next(float in)
    {
        if (wire) return in;
        const double s = flux / most, q = s * s, load = pull * (1.0 + 60.0 * q * q * q);   // its inductance is gone when it is full
        const double v = (static_cast<double>(in) - load * flux) / (1.0 + load * dt);
        flux += dt * v;
        out += follow * (v - out);
        return static_cast<float>(out);
    }

private:
    double dt = 1e-5, most = 1.0, pull = 0.0, follow = 1.0, flux = 0.0, out = 0.0;
    bool wire = true;
};

/// @brief What the ladder needs of its tubes: the current for every cutoff.
struct Followers {
    static constexpr double lowest = 8.0, octaves = 12.0;
    static constexpr int steps = 288;
    Tube tube;
    Parts parts;
    std::array<float, steps + 1> amps{};      ///< for every 24th of an octave from @ref lowest
    double top = 0.0;                         ///< the highest cutoff there is, hertz

    /// @brief The cathode's current and its slopes, read back: the plate's volts hardly move here, so the current is
    ///        a curve of the grid's alone, moved along by what the plate's are off their usual.
    struct Now { double k, kg, kp; };
    Now at(double vg, double vp) const
    {
        const double off = vp - usual;
        const auto cell = [&](double x, double& t) -> const Cell& {
            const double u = std::clamp((x - first) * perVolt, 0.0, cellCount - 0.001);
            const int i = static_cast<int>(u);
            t = u - i;
            return cells[static_cast<std::size_t>(i)];
        };
        double t;
        const Cell& here = cell(vg, t);
        const double w = static_cast<double>(here.w0) + t * static_cast<double>(here.w1), bent = static_cast<double>(here.b0) + t * static_cast<double>(here.b1);
        const double x = vg + off * (w + off * bent), along = 1.0 + off * (static_cast<double>(here.w1) + off * static_cast<double>(here.b1)) * perVolt;
        const Cell& c = cell(x, t);
        const double c1 = static_cast<double>(c.y[1]), c2 = static_cast<double>(c.y[2]), c3 = static_cast<double>(c.y[3]);
        double y = static_cast<double>(c.y[0]) + t * (c1 + t * (c2 + t * c3)), d = (c1 + t * (2.0 * c2 + t * 3.0 * c3)) * perVolt;
        if (x > last) y += (x - last) * d;
        else if (x < first) d = 0.0;
        return {y, d * along, d * (w + 2.0 * off * bent)};
    }
    /// @brief A cathode's conductance at @p i, by which the capacitor is loaded.
    static double conductance(const Tube& t, const Parts& p, double i)
    {
        const double vg = t.bias(i, p.supply - 5.0);
        const auto at = t.at(vg, p.supply - 5.0);
        return at.kg + at.kp;
    }
    void make(const Tube& t, const Parts& p)
    {
        tube = t, parts = p;
        usual = p.supply + t.bias(0.1 * p.current, p.supply);
        first = t.bias(1e-8 * p.current, usual), last = t.bias(4.0 * p.current, usual);
        perVolt = cellCount / (last - first);
        std::array<Tube::Point, cellCount + 1> at;
        std::array<double, cellCount + 1> w{}, bent{};
        const double span = 0.03 * p.supply;
        for (int i = 0; i <= cellCount; ++i) {
            const auto n = static_cast<std::size_t>(i);
            const double vg = first + i / perVolt;
            at[n] = t.at(vg, usual);
            // the grid's volts that do what so much more, and so much less, at the plate does
            const auto worth = [&](double off) {
                const double k = t.at(vg, usual + off).k;
                double x = vg + off * at[n].kp / std::max(at[n].kg, 1e-18);
                for (int s = 0; s < 6; ++s) {
                    const Tube::Point y = t.at(x, usual);
                    x -= std::clamp((y.k - k) / std::max(y.kg, 1e-18), -0.1, 0.1);
                }
                return x - vg;
            };
            const double more = worth(span), less = worth(-span);
            w[n] = (more - less) / (2.0 * span), bent[n] = (more + less) / (2.0 * span * span);
        }
        for (std::size_t i = 0; i < cells.size(); ++i) {
            const Tube::Point &a = at[i], &b = at[i + 1];
            const double y0 = a.k, y1 = b.k, m0 = a.kg / perVolt, m1 = b.kg / perVolt;
            cells[i] = {{static_cast<float>(y0), static_cast<float>(m0), static_cast<float>(3.0 * (y1 - y0) - 2.0 * m0 - m1), static_cast<float>(2.0 * (y0 - y1) + m0 + m1)},
                        static_cast<float>(w[i]), static_cast<float>(w[i + 1] - w[i]), static_cast<float>(bent[i]), static_cast<float>(bent[i + 1] - bent[i])};
        }
        measure(t, p);
    }
    /// @brief The currents by @p t with @p p, whatever is in the sockets (a tube swapped into another's circuit).
    void measure(const Tube& t, const Parts& p)
    {
        constexpr int n = 200;
        std::array<double, n> f{}, i{};
        const double low = std::log(p.current * 1e-5), high = std::log(p.current);
        for (int k = 0; k < n; ++k) {
            i[static_cast<std::size_t>(k)] = std::exp(low + (high - low) * k / (n - 1));
            f[static_cast<std::size_t>(k)] = conductance(t, p, i[static_cast<std::size_t>(k)]) / (4.0 * ms::pi * p.cap);
        }
        top = f[n - 1];
        for (int s = 0; s <= steps; ++s) {
            const double want = lowest * std::pow(2.0, octaves * s / steps);
            int k = 0;
            while (k < n - 2 && f[static_cast<std::size_t>(k + 1)] < want) ++k;
            const auto a = static_cast<std::size_t>(k);
            const double r = std::log(want / f[a]) / std::log(f[a + 1] / f[a]);
            amps[static_cast<std::size_t>(s)] = static_cast<float>(std::min(p.current, i[a] * std::pow(i[a + 1] / i[a], std::max(r, -40.0))));
        }
    }
    float current(float octave) const   ///< over @ref lowest
    {
        const float u = std::clamp(octave * static_cast<float>(steps / octaves), 0.0f, static_cast<float>(steps));
        const int i = std::min(static_cast<int>(u), steps - 1);
        const float a = u - static_cast<float>(i);
        return amps[static_cast<std::size_t>(i)] + a * (amps[static_cast<std::size_t>(i + 1)] - amps[static_cast<std::size_t>(i)]);
    }

private:
    static constexpr int cellCount = 1024;
    struct Cell { float y[4], w0, w1, b0, b1; };   // a cubic, and what a volt at the plate is worth at the grid
    std::array<Cell, cellCount> cells{};
    double usual = 145.0, first = -10.0, last = 0.0, perVolt = 100.0;
};

/// @brief The filter. Each stage's two cathodes are solved for every sample; the resonance around all four is
///        predicted by the slopes of the last, so that it comes without a sample's delay.
class Ladder {
public:
    static constexpr int stages = 4;
    void prepare(double sampleRate) { dt = 1.0 / sampleRate; }
    void reset() { for (Rung& r : rung) r = Rung{}; }
    /// @brief One sample: @p in volts between the grids, @p k the resonance (4 is where it begins to sing), @p amps
    ///        under each tube. The second stage's volts, and the fourth's.
    struct Out { double two, four; };
    Out run(const Followers& f, const Pair& back, double in, double k, double amps)
    {
        const double cap = 2.0 * f.parts.cap / dt;
        // what comes out for what goes in, as far as the last slopes say
        double slope = 1.0, start = 0.0;
        for (const Rung& r : rung) {
            const double h = 2.0 * (cap * r.vd + r.ic), whole = r.g + r.gp + 2.0 * cap;
            const double a = r.g / whole, b = (r.current - r.g * r.ed + (r.g + r.gp) * r.vd + h) / whole;
            start = a * start + b, slope *= a;
        }
        const double push = 1.6 * back.parts.swing / f.parts.swing;   // the divider in front of its grids
        const auto fed = [&](double v) { return static_cast<double>(back.at(static_cast<float>(v * push), 1.0f)) / (back.gain * push); };
        if (k > 1e-6) {
            const double was = fed(last), d = 1e-3 * f.parts.swing, s = (fed(last + d) - fed(last - d)) / (2.0 * d);
            in = (in - k * (was + s * (start - last))) / (1.0 + k * s * slope);
        }
        double a = 0.5 * in, b = -0.5 * in;
        Out out{};
        for (int i = 0; i < stages; ++i) {
            solve(rung[static_cast<std::size_t>(i)], f, a, b, amps * (1.0 + 0.004 * (i - 1)), cap);
            a = rung[static_cast<std::size_t>(i)].v[0], b = rung[static_cast<std::size_t>(i)].v[1];
            if (i == 1) out.two = a - b;
        }
        out.four = last = a - b;
        return out;
    }
    int iterations = 0;

private:
    struct Rung {
        double v[2] = {3.0, 3.0};         ///< the cathodes
        double vd = 0.0, ic = 0.0;        ///< across the capacitor, and through it
        double ed = 0.0, current = 0.0;   ///< the grids' difference, the cathode currents' difference
        double g = 1e-6, gp = 0.0;        ///< the tubes' slopes, the mean of both
    };
    void solve(Rung& r, const Followers& f, double e1, double e2, double amps, double cap)
    {
        const double h = cap * r.vd + r.ic, common = 0.5 * (e1 + e2);
        double v1 = r.v[0], v2 = r.v[1];
        if (std::fabs(0.5 * (v1 + v2) - common) > 40.0) v1 = v2 = common + 3.0;
        Followers::Now a{}, b{};
        for (int n = 0; n < 12; ++n) {
            ++iterations;
            a = f.at(e1 - v1, f.parts.supply - v1), b = f.at(e2 - v2, f.parts.supply - v2);
            const double ic = cap * (v1 - v2) - h;
            const auto sink = [&](double v, double& slope) {   // a transistor from -15 V: no current with no volts left
                slope = 0.0;
                if (v > -12.0) return amps;
                const double e = std::exp(-std::max(0.0, v + 14.5) / 0.3);
                slope = v > -14.5 ? amps * e / 0.3 : 0.0;
                return amps * (1.0 - e);
            };
            double s1, s2;
            const double f1 = a.k - sink(v1, s1) - ic, f2 = b.k - sink(v2, s2) + ic;
            const double a1 = -(a.kg + a.kp) - cap - s1 - 1e-12, b2 = -(b.kg + b.kp) - cap - s2 - 1e-12;
            const double det = a1 * b2 - cap * cap;
            double d1 = -(f1 * b2 - cap * f2) / det, d2 = -(a1 * f2 - cap * f1) / det;
            const double big = std::max(std::fabs(d1), std::fabs(d2));
            if (big > 2.0) d1 *= 2.0 / big, d2 *= 2.0 / big;
            v1 += d1, v2 += d2;
            if (big < 1e-3) {   // what is left is the square of it; the currents go along by their slopes
                a.k -= (a.kg + a.kp) * d1, b.k -= (b.kg + b.kp) * d2;
                break;
            }
        }
        const double vd = v1 - v2;
        r.ic = cap * vd - h;
        r.vd = vd;
        r.v[0] = v1, r.v[1] = v2;
        r.ed = e1 - e2;
        r.current = a.k - b.k;
        r.g = 0.5 * (a.kg + b.kg), r.gp = 0.5 * (a.kp + b.kp);
        if (!std::isfinite(v1 + v2 + r.ic)) r = Rung{};
    }
    std::array<Rung, stages> rung{};
    double dt = 1.0 / 96000.0, last = 0.0;
};

}  // namespace valve
