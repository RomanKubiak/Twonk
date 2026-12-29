#pragma once

/// @file Stages.hpp
/// @brief The valve synth's circuits (scripture/brain/cells/valve.md has their drawings and parts):
///  - @ref valve::Pair "Pair": two tubes with their cathodes joined on a transistor's current: the VCA, the ring modulator, the
///    pulse, the sub's sine, the resonance. Nothing in it remembers, so it is solved once for every input and
///    current and read back from a table.
///  - @ref valve::Ladder "Ladder": four stages of two cathode followers each, a transistor's current under every one and a capacitor
///    between the two: the current sets what the cathodes look like to the capacitor, so the cutoff.
///  - @ref valve::Stage "Stage": one tube with a plate resistor: a triode oscillator's output, the ring modulator's amplifier.
/// Each is worked out for several supplies (@ref valve::Rail) and read between two of them, so the supply can move while it plays.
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

/// @brief Where the plates' supply stands: the parts stay those of its usual volts, the tubes' curves are had for
///        @c levels supplies and read between two of them.
struct Rail {
    static constexpr int levels = 8, usual = 5;
    static constexpr double down = 1.5, up = 1.29099;   ///< from one to the next, under and over the usual
    int level = usual;
    float part = 0.0f;    ///< of the way to the next
    double share = 1.0;   ///< of the usual volts
    static double of(int level) { return level <= usual ? std::pow(down, level - usual) : std::pow(up, level - usual); }
    static Rail at(double share)
    {
        const double lg = std::log2(std::max(share, 1e-3)), u = std::clamp(usual + (lg <= 0.0 ? lg / 0.5849625 : lg / 0.3684828), 0.0, levels - 1.0);
        Rail r;
        r.level = std::min(static_cast<int>(u), levels - 2), r.part = static_cast<float>(u - r.level), r.share = share;
        return r;
    }
    bool plain() const { return level == usual && part == 0.0f; }
};

/// @brief What a cathode too cold for @p amps passes of them: @p starve is one over the most it can give, 0 where that
///        is plenty.
inline float emitted(float amps, float starve) { const float q = amps * starve; return amps / std::sqrt(1.0f + q * q); }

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
struct Plate { double volts, amps, cathode; };   // the cathode has the grid's current as well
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
    return {v, (p.supply - v) / p.load, at.k + t.grid(vgk)};
}

/// @brief Two tubes on one tail. @c at is the difference of the plates, 1 when one tube has all of the full current,
///        for a difference of the grids and the square root of the tail's share of its full current (up to 1.25: half as
///        much again and a little).
class Pair {
public:
    static constexpr float most_y = 1.25f;
    /// @brief @p all: for every supply, not only the usual.
    void make(const Tube& t, const Parts& p, double mismatch = 0.03, bool all = true)
    {
        parts = p;
        const double full = 2.0 * p.current, whole = p.load * full;
        reach = 4.5 * p.swing;
        emits = t.emission / p.current, whole_ = all;
        std::array<double, 2> plates{};
        Parts now = p;
        double vk = 0.0;
        Plate a{}, b{};
        const auto left = [&](double x, double amps) {   // what the cathodes pass at vk over what the tail wants
            a = plateOf(t, now, 0.5 * x - vk, vk, a.volts != 0.0 ? a.volts : now.supply);
            b = plateOf(t, now, -0.5 * x - vk, vk, b.volts != 0.0 ? b.volts : now.supply);
            const double f = a.cathode + (1.0 - mismatch) * b.cathode - amps;
            if (!std::isfinite(f)) { a = b = {}; return 1e9; }   // grids so far over the cathodes that no number is left
            return f;
        };
        const auto solve = [&](double x, double amps) {   // the cathodes' voltage where both together pass it, from the last
            const double start = vk;
            double low = lowest, high = highest, flow = 1.0, fhigh = -amps;
            bool under = false, over = false;
            for (double reach_ = 0.05; !(under && over) && reach_ < 200.0; reach_ *= 4.0) {   // between which two it is
                if (!under) {
                    vk = std::max(lowest, start - reach_);
                    if (const double f = left(x, amps); f > 0.0) low = vk, flow = f, under = true;
                    else { high = vk, fhigh = f, over = true; if (vk <= lowest) break; }   // the transistor has no volts left: less it is
                }
                if (!over) {
                    vk = std::min(highest, start + reach_);
                    if (const double f = left(x, amps); f <= 0.0) high = vk, fhigh = f, over = true;
                    else { low = vk, flow = f, under = true; if (vk >= highest) break; }
                }
            }
            for (int i = 0; under && over && i < 60 && high - low > 1e-7; ++i) {   // secants that keep it between
                vk = i % 12 == 11 ? 0.5 * (low + high) : std::clamp((low * fhigh - high * flow) / (fhigh - flow), low + 1e-3 * (high - low), high - 1e-3 * (high - low));
                const double f = left(x, amps);
                if (std::fabs(f) < 1e-7 * amps) break;
                if (f > 0.0) low = vk, flow = f, fhigh *= 0.5;
                else high = vk, fhigh = f, flow *= 0.5;
            }
            plates = {a.amps, (1.0 - mismatch) * b.amps};
            return vk;
        };
        rest = -solve(0.0, full);
        most = plates[0];
        for (int l = 0; l < Rail::levels; ++l) {
            if (!all && l != Rail::usual) continue;
            Field& f = fields[static_cast<std::size_t>(l)];
            const double share = Rail::of(l);
            now.supply = p.supply * share, now.screen = p.screen < 0.0 ? p.screen : p.screen * share;
            f = {l == Rail::usual ? 257 : 129, l == Rail::usual ? 41 : 21, {}};
            f.table.assign(static_cast<std::size_t>(f.across * f.up), 0.0f);
            for (int j = 1; j < f.up; ++j)
                for (int n = 0; n < f.across; ++n) {
                    const int i = j & 1 ? n : f.across - 1 - n;   // there and back: each begins where the last was
                    const double y = static_cast<double>(most_y) * j / (f.up - 1), u = 2.0 * i / (f.across - 1) - 1.0;
                    solve(reach * u, full * y * y);
                    f.table[static_cast<std::size_t>(j * f.across + i)] = static_cast<float>(p.load * (plates[0] - plates[1]) / whole);
                }
        }
        const double d = 0.02 * reach;
        gain = (at(static_cast<float>(d), 1.0f) - at(static_cast<float>(-d), 1.0f)) / (2.0 * d);
        null = static_cast<float>(-0.85 * at(0.0f, 1.0f) / std::max(gain, 1e-9));
    }
    float at(float x, float y) const { return fields[Rail::usual].at(x / static_cast<float>(reach), y); }
    /// @brief The same with the supply at @p rail and cathodes too cold by @p starve.
    float at(float x, float y, const Rail& rail, float starve) const
    {
        const float u = x / static_cast<float>(reach);
        float d = fields[static_cast<std::size_t>(whole_ ? rail.level : Rail::usual)].at(u, y);
        if (rail.part > 0.0f && whole_) d += rail.part * (fields[static_cast<std::size_t>(rail.level + 1)].at(u, y) - d);
        if (starve <= 0.0f) return d;
        // the tail has what it asks for as far as both cathodes can give it, and one tube no more than its own can
        const float asked = y * y, both = 2.0f / starve, q = asked / both, sum = asked / std::sqrt(std::sqrt(1.0f + q * q * q * q));
        const float room = std::max(both - sum, 1e-6f), e = d * (sum / std::max(asked, 1e-9f)) / room;
        return e * room / std::sqrt(1.0f + e * e);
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
    double emits = 30.0;   ///< what a hot cathode could give, in tubes' currents (parts.current)

private:
    static constexpr double lowest = -15.0, highest = 60.0;   // the tail's transistor stands on -15 V
    struct Field {
        int across = 0, up = 0;
        std::vector<float> table;
        float at(float x, float y) const
        {
            const float u = (std::clamp(x, -1.0f, 1.0f) + 1.0f) * 0.5f * static_cast<float>(across - 1);
            const float w = std::clamp(y, 0.0f, most_y) * static_cast<float>(up - 1) / most_y;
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
    };
    std::array<Field, Rail::levels> fields;
    bool whole_ = false;   // every supply's is there, not only the usual
};

/// @brief A wavefolder of five pairs: their grids stand at five steps of a divider, their plates are crossed over by
///        turns, so what one turns up the next turns down again. In: 1 is from one pair to the next.
class Folder {
public:
    void make(const Pair& q)
    {
        // a step: where a pair has turned over nine tenths of the way, and half as far again. Closer, they cancel
        float turned = 0.1f;
        const auto swing = static_cast<float>(q.parts.swing), whole = std::fabs(q.at(4.4f * swing, 1.0f));
        while (turned < 4.0f && q.at(turned * swing + q.null, 1.0f) < 0.9f * whole) turned += 0.05f;
        const double step = 1.5 * static_cast<double>(turned * swing);
        for (int l = 0; l < Rail::levels; ++l) {
            Rail rail;
            rail.level = l;
            for (int i = 0; i < points; ++i) {
                const double x = reach * (2.0 * i / (points - 1) - 1.0);
                float y = 0.0f;
                for (int k = -2; k <= 2; ++k) y += (k & 1 ? -1.0f : 1.0f) * q.at(static_cast<float>((x - k) * step) + q.null, 1.0f, rail, 0.0f);
                table[static_cast<std::size_t>(l)][static_cast<std::size_t>(i)] = y;
            }
        }
        float most = 0.05f;   // its first turns are brought to 1
        for (int i = points / 2; i < points / 2 + points / 4; ++i) most = std::max(most, std::fabs(table[Rail::usual][static_cast<std::size_t>(i)]));
        for (auto& t : table) for (float& y : t) y /= most;
    }
    float at(float x, const Rail& rail) const
    {
        const float u = (std::clamp(x / static_cast<float>(reach), -1.0f, 1.0f) + 1.0f) * 0.5f * (points - 1);
        const int i = std::min(static_cast<int>(u), points - 2);
        const float a = u - static_cast<float>(i);
        const auto of = [&](int l) { const float* t = &table[static_cast<std::size_t>(l)][static_cast<std::size_t>(i)]; return t[0] + a * (t[1] - t[0]); };
        const float y = of(rail.level);
        return rail.part > 0.0f ? y + rail.part * (of(rail.level + 1) - y) : y;
    }

private:
    static constexpr int points = 1025;
    static constexpr double reach = 3.5;
    std::array<std::array<float, points>, Rail::levels> table{};
};

/// @brief One tube, its grid on a stopper, its cathode on a battery (a resistor with a large capacitor).
class Stage {
public:
    static constexpr int points = 257;
    void make(const Tube& t, const Parts& p)
    {
        const double wanted = t.bias(0.5 * p.current, 0.6 * p.supply, p.screen);
        const double bias = std::max(0.0, -wanted), tilt = std::min(0.0, -wanted);   // tilt: a grid that rests over its cathode
        emits = t.emission / p.current;
        double resistor = 0.0;   // under the cathode: with less current there is less over it
        for (int turn = 0; turn < Rail::levels; ++turn) {
            const int l = turn == 0 ? Rail::usual : turn <= Rail::usual ? turn - 1 : turn;   // the usual first: it has the resistor
            const double share = Rail::of(l);
            Parts now = p;
            now.supply = p.supply * share, now.screen = p.screen < 0.0 ? p.screen : p.screen * share;
            double under = bias;
            if (l == Rail::usual) resistor = bias / std::max(plateOf(t, now, -bias, 0.0, now.supply).cathode, 1e-12);
            else if (bias > 0.0) {
                double low = 0.0, high = 4.0 * bias;
                for (int i = 0; i < 40; ++i) {
                    under = 0.5 * (low + high);
                    (plateOf(t, now, -under, 0.0, now.supply).cathode * resistor > under ? low : high) = under;
                }
            }
            double last = now.supply;
            for (int i = 0; i < points; ++i) {
                const double in = p.swing * reach * (2.0 * i / (points - 1) - 1.0);
                double vg = in - under - tilt * std::min(share, 1.0);
                if (vg > 0.0 && tilt == 0.0) vg = vg / (1.0 + 0.6 * vg / p.swing);   // the grid takes current through its stopper
                const Plate at = plateOf(t, now, vg, 0.0, last);
                last = at.volts;
                table[static_cast<std::size_t>(l)][static_cast<std::size_t>(i)] = static_cast<float>(at.amps / p.current);
            }
        }
        const auto& v = table[Rail::usual];
        level = static_cast<float>(1.0 / std::max(static_cast<double>(v[points / 2 + 4] - v[points / 2 - 4]) / (8.0 * 2.0 * reach / (points - 1)), 1e-9));
    }
    /// @brief 1 in, about 1 out: bent as the tube bends it. What stands at the plate with nothing in is taken off, as
    ///        the capacitor after it does.
    float at(float x) const { return level * (read(Rail::usual, x) - table[Rail::usual][points / 2]); }
    float at(float x, const Rail& rail, float starve) const
    {
        const auto now = [&](float v) {
            float i = read(rail.level, v);
            if (rail.part > 0.0f) i += rail.part * (read(rail.level + 1, v) - i);
            return emitted(i, starve);
        };
        return level * (now(x) - now(0.0f));
    }
    double emits = 30.0;   ///< as a pair's

private:
    static constexpr double reach = 3.0;
    float read(int l, float x) const
    {
        const auto& t = table[static_cast<std::size_t>(l)];
        const float u = (std::clamp(x / static_cast<float>(reach), -1.0f, 1.0f) + 1.0f) * 0.5f * (points - 1);
        const int i = std::min(static_cast<int>(u), points - 2);
        const float a = u - static_cast<float>(i);
        return t[static_cast<std::size_t>(i)] + a * (t[static_cast<std::size_t>(i + 1)] - t[static_cast<std::size_t>(i)]);
    }
    std::array<std::array<float, points>, Rail::levels> table{};   ///< the plate's current, in parts.current
    float level = 1.0f;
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

/// @brief A follower's cathode current at one supply, and its slopes, read back: the plate's volts hardly move here, so
///        the current is a curve of the grid's alone, moved along by what the plate's are off their usual.
class Curve {
public:
    struct Now { double k, kg, kp; };
    Now at(double vg, double vp) const
    {
        const double off = std::max(vp - usual, -0.6 * usual);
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
    void make(const Tube& t, double supply_, double current)
    {
        supply = supply_;
        usual = supply + t.bias(0.1 * current, supply);
        first = t.bias(1e-8 * current, usual), last = t.bias(4.0 * current, usual);
        perVolt = cellCount / (last - first);
        std::array<Tube::Point, cellCount + 1> at;
        std::array<double, cellCount + 1> w{}, bent{};
        const double span = 0.03 * supply;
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
        for (int i = 0; i <= rests; ++i) rest[static_cast<std::size_t>(i)] = static_cast<float>(t.bias(current * std::exp2(i / 4.0 - rests / 4.0 + 1.0), usual));
        most = current;
    }
    /// @brief The grid's volts over the cathode that pass @p octave: log2 of the current in tubes' currents.
    float resting(float octave) const
    {
        const float u = std::clamp(octave * 4.0f + rests - 4.0f, 0.0f, rests - 0.001f);
        const auto i = static_cast<std::size_t>(u);
        return rest[i] + (u - static_cast<float>(i)) * (rest[i + 1] - rest[i]);
    }
    double supply = 150.0, most = 1e-3;

private:
    static constexpr int cellCount = 1024, rests = 80;
    struct Cell { float y[4], w0, w1, b0, b1; };   // a cubic, and what a volt at the plate is worth at the grid
    std::array<Cell, cellCount> cells{};
    std::array<float, rests + 1> rest{};
    double usual = 145.0, first = -10.0, last = 0.0, perVolt = 100.0;
};

/// @brief What the ladder needs of its tubes: the current for every cutoff.
struct Followers {
    static constexpr double lowest = 8.0, octaves = 12.0;
    static constexpr int steps = 288;
    Tube tube;
    Parts parts;
    double emits = 30.0;                      ///< as a pair's
    double grid = 0.0;                        ///< the grid's current: this times its volts over the cathode ^1.5
    std::array<float, steps + 1> amps{};      ///< for every 24th of an octave from @c lowest
    double top = 0.0;                         ///< the highest cutoff there is, hertz
    std::array<Curve, Rail::levels> curves;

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
        emits = t.emission / p.current, grid = t.grid(1.0);
        for (int l = 0; l < Rail::levels; ++l) curves[static_cast<std::size_t>(l)].make(t, p.supply * Rail::of(l), p.current);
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
    float current(float octave) const   ///< over @c lowest
    {
        const float u = std::clamp(octave * static_cast<float>(steps / octaves), 0.0f, static_cast<float>(steps));
        const int i = std::min(static_cast<int>(u), steps - 1);
        const float a = u - static_cast<float>(i);
        return amps[static_cast<std::size_t>(i)] + a * (amps[static_cast<std::size_t>(i + 1)] - amps[static_cast<std::size_t>(i)]);
    }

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
    /// @brief How its tubes are fed, where that is not as usual.
    struct Feed {
        Rail rail;
        float starve = 0.0f, backStarve = 0.0f;   ///< the followers', the resonance's
        float backTail = 1.0f;                    ///< the resonance's tail: the root of its share of its current
        bool plain() const { return rail.plain() && starve <= 0.0f && backStarve <= 0.0f && backTail == 1.0f; }
    };
    Out run(const Followers& f, const Pair& back, double in, double k, double amps) { return run<false>(f, back, in, k, amps, Feed{}); }
    Out run(const Followers& f, const Pair& back, double in, double k, double amps, const Feed& feed)
    {
        return feed.plain() ? run<false>(f, back, in, k, amps, feed) : run<true>(f, back, in, k, amps, feed);
    }
    int iterations = 0;

private:
    template <bool moved> Out run(const Followers& f, const Pair& back, double in, double k, double amps, const Feed& feed)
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
        const auto fed = [&](double v) {
            const auto x = static_cast<float>(v * push);
            return static_cast<double>(moved ? back.at(x, feed.backTail, feed.rail, feed.backStarve) : back.at(x, 1.0f)) / (back.gain * push);
        };
        if (k > 1e-6) {
            const double was = fed(last), d = 1e-3 * f.parts.swing, s = (fed(last + d) - fed(last - d)) / (2.0 * d);
            in = (in - k * (was + s * (start - last))) / (1.0 + k * s * slope);
        }
        double a = 0.5 * in, b = -0.5 * in;
        Out out{};
        if constexpr (moved) {
            // between two supplies the two curves are laid over each other where the tubes rest, and read between
            const Curve &one = f.curves[static_cast<std::size_t>(feed.rail.level)], &two = f.curves[static_cast<std::size_t>(feed.rail.level + 1)];
            const auto octave = static_cast<float>(std::log2(std::max(amps, 1e-15) / f.parts.current));
            apart = static_cast<double>(one.resting(octave) - two.resting(octave));
            cold = static_cast<double>(feed.starve) / f.parts.current;
            const double rests = static_cast<double>(one.resting(octave)) - static_cast<double>(feed.rail.part) * apart;
            double along = 0.0;
            for (Rung& r : rung) along += rested - rests, r.v[0] += along, r.v[1] += along;   // the cathodes go along, each on the one before: where to begin
            rested = rests;
        }
        for (int i = 0; i < stages; ++i) {
            Rung& here = rung[static_cast<std::size_t>(i)];
            double own1 = amps * (1.0 + 0.004 * (i - 1)), own2 = own1;
            if constexpr (moved)
                if (i + 1 < stages) own1 += rung[static_cast<std::size_t>(i + 1)].grid[0], own2 += rung[static_cast<std::size_t>(i + 1)].grid[1];   // the next one's grids
            solve<moved>(here, f, feed.rail, a, b, own1, own2, cap);
            a = rung[static_cast<std::size_t>(i)].v[0], b = rung[static_cast<std::size_t>(i)].v[1];
            if (i == 1) out.two = a - b;
        }
        out.four = last = a - b;
        return out;
    }
    struct Rung {
        double v[2] = {3.0, 3.0};         ///< the cathodes
        double vd = 0.0, ic = 0.0;        ///< across the capacitor, and through it
        double ed = 0.0, current = 0.0;   ///< the grids' difference, the cathode currents' difference
        double g = 1e-6, gp = 0.0;        ///< the tubes' slopes, the mean of both
        double grid[2] = {};              ///< what the grids take: only where the supply is so low that they are over the cathodes
    };
    template <bool moved> void solve(Rung& r, const Followers& f, const Rail& rail, double e1, double e2, double amps1, double amps2, double cap)
    {
        const auto level = static_cast<std::size_t>(rail.level);
        const Curve &one = f.curves[level], &two = f.curves[std::min<std::size_t>(level + 1, Rail::levels - 1)];
        const double part = static_cast<double>(rail.part);
        const auto tube = [&](double vg, double vk) {
            if constexpr (!moved) return one.at(vg, one.supply - vk);
            Curve::Now n = one.at(vg + part * apart, one.supply - vk);
            if (part > 0.0) {
                const Curve::Now m = two.at(vg - (1.0 - part) * apart, two.supply - vk);
                n = {n.k + part * (m.k - n.k), n.kg + part * (m.kg - n.kg), n.kp + part * (m.kp - n.kp)};
            }
            if (cold > 0.0) {
                const double q = n.k * cold, d = 1.0 / std::sqrt(1.0 + q * q), s = d * d * d;
                n = {n.k * d, n.kg * s, n.kp * s};
            }
            if (vg > 0.0) { const double root = std::sqrt(vg); n.k += f.grid * vg * root, n.kg += 1.5 * f.grid * root; }
            return n;
        };
        const double h = cap * r.vd + r.ic, common = 0.5 * (e1 + e2);
        double v1 = r.v[0], v2 = r.v[1];
        if (std::fabs(0.5 * (v1 + v2) - common) > 40.0) v1 = v2 = common + 3.0;
        Curve::Now a{}, b{};
        for (int n = 0; n < 12; ++n) {
            ++iterations;
            a = tube(e1 - v1, v1), b = tube(e2 - v2, v2);
            const double ic = cap * (v1 - v2) - h;
            const auto sink = [](double v, double amps, double& slope) {   // a transistor from -15 V: no current with no volts left
                slope = 0.0;
                if (v > -12.0) return amps;
                const double e = std::exp(-std::max(0.0, v + 14.5) / 0.3);
                slope = v > -14.5 ? amps * e / 0.3 : 0.0;
                return amps * (1.0 - e);
            };
            double s1, s2;
            const double f1 = a.k - sink(v1, amps1, s1) - ic, f2 = b.k - sink(v2, amps2, s2) + ic;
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
        if constexpr (moved) {
            const auto takes = [&](double vg) { return vg > 0.0 ? std::min(f.grid * vg * std::sqrt(vg), 0.5 * f.parts.current) : 0.0; };
            r.grid[0] = takes(e1 - v1), r.grid[1] = takes(e2 - v2);
        }
        if (!std::isfinite(v1 + v2 + r.ic)) r = Rung{};
    }
    std::array<Rung, stages> rung{};
    double dt = 1.0 / 96000.0, last = 0.0;
    double rested = 0.0;              // the grid volts the tubes rested at, a sample ago
    double apart = 0.0, cold = 0.0;   // of the sample: the two curves' distance in grid volts, one over the most amps
};

}  // namespace valve
