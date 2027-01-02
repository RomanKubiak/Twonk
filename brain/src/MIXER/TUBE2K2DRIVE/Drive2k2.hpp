#pragma once

#include "cell/Halfband.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

/// @file Drive2k2.hpp
/// @brief 2K2DRIVE: an overdrive on one 2K2M pentode at 150 V, as a circuit simulation: its two op-amp stages on a single
///        12 V, the three vactrols that open the second, the tube with its screen and its grid current, the two-knob tone stack.
///
/// The circuit is the project 2k2drive's (2k2drive_design.md), its part numbers are used here. At four times the rate, a
/// sample at a time:
///  - U1A, 5.7 times; U1B, 3 to 220 times as DRIVE and the lit LDR set its leg. Both clip where a TL072 on 12 V does, and
///    their legs' capacitors charge while they do.
///  - C16 into the grid through R22: above the filament the grid conducts, clips and charges C16, so the bias walks down
///    and comes back in a tenth of a second.
///  - V1: the plate current of Tube2k2m.hpp's 2K2M (from the datasheet), its screen on the soft divider R25 / R26 / C17 that
///    sags, its plate on R24 until the pentode's knee. The supply sags through R4.
///  - C18 and the tone stack, which load the plate: solved as one network with the knobs' resistances in it.
///  - GAIN, C21, the clamps and U2A.
/// The LED of the vactrol chosen shines on an LDR beside DRIVE: what it lets through follows the light in its own time.
namespace k2d {

constexpr double tau = 6.283185307179586;

/// @brief The panel.
struct Settings {
    double inputDb = 0;    ///< 0 dB: full scale is a guitar's 0.25 V
    double drive = 0.5;    ///< DRIVE, 0..1: its 100 k turned away
    double cv = 0;         ///< the CV jack, 0..5 V
    double follow = 0;     ///< how much of the follower is added to it, 0..1 (not on the board)
    int vactrol = 1;       ///< 0 red, 1 green, 2 blue
    double treble = 0.5, low = 0.5, gain = 0.5;   ///< 0..1
    double screen = 0.5;   ///< R26: 0 100 k (tight), 0.5 220 k as built, 1 470 k (soft)
};

/// @brief A log pot's fraction at rotation @p x: 10 % half way.
inline double logTaper(double x) { return (std::pow(81.0, std::clamp(x, 0.0, 1.0)) - 1.0) / 80.0; }

/// @brief The three LED and LDR pairs, one in use. Once a sample at the rate.
class Vactrol {
public:
    void prepare(double rate) { dt = 1.0 / rate, rest(); }
    void rest() { g = std::log(dark), lit = 0; }
    /// @brief The LED's colour and the volts on the CV jack. @return the LDR's conductance.
    double next(int colour, double volts)
    {
        const auto& k = kinds[static_cast<std::size_t>(std::clamp(colour, 0, 2))];
        lit = std::clamp(volts, 0.0, 5.7) / 470.0;   // the op-amp and Q1: amperes, whatever the colour
        const double to = std::log(dark + std::pow(lit / 0.0106 * k.sees, 0.75) / 1100.0);
        g += (to - g) * (1.0 - std::exp(-dt / (to > g ? k.up : k.down)));
        return std::exp(g);
    }
    double light() const { return lit / 0.0106; }   ///< the LED's, 1 at 5 V

private:
    static constexpr double dark = 1.0 / 3.0e6;   ///< an LDR with no light, siemens
    struct Kind { double sees, up, down; };       ///< how well CdS sees the colour; seconds to open and to close
    static constexpr std::array<Kind, 3> kinds{{{0.34, 0.012, 0.055}, {1.0, 0.004, 0.022}, {0.14, 0.030, 0.140}}};
    double dt = 1.0 / 48000.0, g = 0, lit = 0;
};

/// @brief A non-inverting op-amp stage: gain above the corner of its leg's capacitor, a roof from the one over its feedback,
///        and the rails. When it clips the leg's capacitor is charged by what the output can give.
class Stage {
public:
    Stage(double feedback, double over, double leg) : rf(feedback), cf(over), cg(leg) {}
    void prepare(double rate) { dt = 1.0 / rate, pole = 1.0 - std::exp(-dt / (rf * cf)), rest(); }
    void rest() { vc = smooth = 0; }
    /// @brief @p x volts in, @p rg the leg's resistance.
    double run(double x, double rg)
    {
        const double want = (x - vc) / rg * rf;
        smooth += (want - smooth) * pole;
        const double out = rails(x + smooth);
        const double minus = std::fabs(x + smooth) < knee ? x : (out / rf + vc / rg) / (1.0 / rf + 1.0 / rg);
        if (minus != x) smooth = std::clamp(smooth, -2.0 * rail - std::fabs(x), 2.0 * rail + std::fabs(x));
        vc += (minus - vc) / rg * dt / cg;
        return out;
    }
    /// @brief A TL072 between 0 and 12 V about half of them: straight, then a short bend.
    static double rails(double v)
    {
        const double a = std::fabs(v);
        if (a <= knee) return v;
        const double over = (a - knee) / (rail - knee);
        return std::copysign(knee + (rail - knee) * over / std::sqrt(1.0 + over * over), v);
    }
    static constexpr double rail = 4.8, knee = 4.2;

private:
    double rf, cf, cg, dt = 1.0 / 192000.0, pole = 1, vc = 0, smooth = 0;
};

/// @brief The plate's load: R24, C18 and the tone stack with R29 and GAIN behind it, by nodes, the capacitors as the
///        trapezoidal rule has them. Nonlinear is only the current the tube draws, so the nodes are solved ahead.
class Network {
public:
    void prepare(double rate) { dt = 1.0 / rate, rest(); }
    void rest() { h = {}; }
    /// @brief The knobs' rotations (TREBLE's and LOW's pots are 250 k log).
    void turn(double treble, double low)
    {
        enum { P, A, C, B, D, T, nodes };
        std::array<std::array<double, nodes>, nodes> g{};
        const auto join = [&](int a, int b, double s) { const auto i = static_cast<std::size_t>(a), j = static_cast<std::size_t>(b); g[i][i] += s, g[j][j] += s, g[i][j] -= s, g[j][i] -= s; };
        const auto ground = [&](int a, double s) { g[static_cast<std::size_t>(a)][static_cast<std::size_t>(a)] += s; };
        const double up = logTaper(treble), deep = logTaper(low);
        for (std::size_t i = 0; i < 3; ++i) cap[i] = 2.0 * farads[i] / dt;
        ground(P, 1.0 / ra + 1.0 / ri), join(P, A, cap[0]), join(A, C, cap[1]), join(A, B, 1.0 / 56.0e3), join(B, D, cap[2]);
        join(C, T, 1.0 / (250.0e3 * (1.0 - up) + 100.0)), join(T, D, 1.0 / (250.0e3 * up + 100.0)), ground(T, 1.0 / 570.0e3);
        ground(D, 1.0 / (250.0e3 * deep + 6.8e3));
        // what each source (into the plate, and the capacitors' pasts) gives at each node
        std::array<std::array<double, 4>, nodes> x{};
        x[P][0] = 1, x[P][1] = 1, x[A][1] = -1, x[A][2] = 1, x[C][2] = -1, x[B][3] = 1, x[D][3] = -1;
        for (std::size_t i = 0; i < nodes; ++i) {   // symmetric and heavy on its diagonal: no pivoting
            const double by = 1.0 / g[i][i];
            for (double& v : g[i]) v *= by;
            for (double& v : x[i]) v *= by;
            for (std::size_t j = 0; j < nodes; ++j) {
                if (j == i) continue;
                const double f = g[j][i];
                for (std::size_t k = 0; k < nodes; ++k) g[j][k] -= f * g[i][k];
                for (std::size_t k = 0; k < 4; ++k) x[j][k] -= f * x[i][k];
            }
        }
        for (std::size_t k = 0; k < 4; ++k)
            out[0][k] = x[P][k], out[1][k] = x[P][k] - x[A][k], out[2][k] = x[A][k] - x[C][k], out[3][k] = x[B][k] - x[D][k], out[4][k] = x[T][k];
    }
    /// @brief The plate's volts with the supply at @p e and no tube; each ampere takes @ref source of them.
    double open(double e) { return base = e / ra, row(0); }
    double source() const { return out[0][0]; }
    /// @brief The tube draws @p amps. @return the volts at TREBLE's wiper.
    double draw(double amps)
    {
        base -= amps;
        const double v0 = row(1), v1 = row(2), v2 = row(3), t = row(4);
        h[0] = 2.0 * cap[0] * v0 - h[0], h[1] = 2.0 * cap[1] * v1 - h[1], h[2] = 2.0 * cap[2] * v2 - h[2];
        return t;
    }
    static constexpr double ra = 100.0e3, ri = 1.0e6;   ///< R24; the pentode's own resistance

private:
    double row(std::size_t r) const { return out[r][0] * base + out[r][1] * h[0] + out[r][2] * h[1] + out[r][3] * h[2]; }
    static constexpr std::array<double, 3> farads{22.0e-9, 470.0e-12, 22.0e-9};   ///< C18, C19, C20
    double dt = 1.0 / 192000.0, base = 0;
    std::array<double, 3> h{}, cap{};
    std::array<std::array<double, 4>, 5> out{};
};

/// @brief One channel of it.
class Channel {
public:
    void prepare(double rate)
    {
        fs = rate, dt = 0.25 / rate;
        pre.prepare(4.0 * rate), boost.prepare(4.0 * rate), net.prepare(4.0 * rate);
        rest();
    }
    /// @brief To where it stands switched on and quiet.
    void rest()
    {
        pre.rest(), boost.rest(), net.rest();
        up = {}, up2 = {}, down = {}, down2 = {};
        inX = inY = c12 = c21 = 0, c16 = 0, hv = 120, vg2 = 48;
        net.turn(treble, low);
        for (int i = 0; i < 20000; ++i) settle();   // the slow capacitors, in long steps
        for (int i = 0; i < 4000; ++i) tube(0), c21 = 0;
    }
    /// @brief The knobs, as they stand for the next samples (every few dozen: they glide outside).
    void turn(const Settings& s)
    {
        if (s.treble != treble || s.low != low) net.turn(treble = s.treble, low = s.low);
        level = logTaper(s.gain);
        const double r26 = s.screen < 0.5 ? 100.0e3 + 240.0e3 * s.screen : 220.0e3 + 500.0e3 * (s.screen - 0.5);
        part = r26 / (330.0e3 + r26), screenR = 330.0e3 * part;
    }
    /// @brief A sample: @p x volts at the input jack, @p leg the resistance of DRIVE and the LDR. @return volts at the output jack.
    double run(double x, double leg)
    {
        double a = 0, b = 0;
        std::array<double, 4> q{};
        up.run(x, a, b), up2[0].run(a, q[0], q[1]), up2[0].run(b, q[2], q[3]);
        for (double& v : q) v = sample(v, leg);
        const double first = down2.run(q[0], q[1]);
        return down.run(first, down2.run(q[2], q[3]));
    }
    double plate() const { return plateV; }     ///< volts
    double grid() const { return gridV; }       ///< volts from the filament
    double screenVolts() const { return vg2; }
    double supply() const { return hv; }
    double current() const { return amps; }     ///< the plate's, amperes

private:
    static double current(double vg, double s)   // the plate's; Tube2k2m.cpp's plateCurrent
    {
        return s * std::sqrt(s) * 2.48e-3 * std::exp(0.383 * (std::min(vg / s, 0.6) + 0.5));
    }
    double sample(double x, double leg)
    {
        // C9 and R10, U1A, C12, U1B with C14 in its leg
        inY = (inY + x - inX) * (1.0 - dt / 0.1), inX = x;
        const double one = pre.run(inY, 10.0e3);
        c12 += (one - c12) * dt / 1.0;
        const double two = boost.run(one - c12, 1000.0 + leg);
        // GAIN's wiper through C21 to the clamps and U2A
        const double wiper = tube(two) * level * (100.0 / 570.0);
        c21 += (wiper - c21) * dt / 0.11;
        return Stage::rails(wiper - c21);
    }
    double tube(double u)
    {
        const double e = u - c16;   // behind C16, R23 1 M to ground
        double vg = e + bias, ig = 0;
        if (vg > 0) ig = vg / (33.0e3 + 1500.0), vg = ig * 1500.0;
        c16 += (e / 1.0e6 + ig) * dt / 100.0e-9;
        gridV = vg;
        const double ia = current(vg, std::max(vg2, 2.0) / 75.0);
        const double open = net.open(hv), rs = net.source();
        double v = open - rs * ia;
        if (v < kneeV + 6.0 * soft) v = kneeV + soft * std::log1p(std::exp((v - kneeV) / soft));
        plateV = v, amps = (open - v) / rs;
        const double t = net.draw(amps);
        const double ig2 = 0.3 * ia + std::max(0.0, ia - amps);   // what the plate cannot take the screen does
        vg2 += ((hv * part - vg2) / screenR - ig2) * dt / 220.0e-9;
        hv += ((150.0 - hv) / 10.0e3 - (hv - v) / Network::ra - (hv - vg2) / 330.0e3) * dt / 22.0e-6;
        return t;
    }
    void settle()   // the quiet point of screen, plate and supply, without their capacitors
    {
        const double ia = current(bias, std::max(vg2, 2.0) / 75.0);
        const double v = std::max(kneeV, (hv / Network::ra - ia) / (1.0 / Network::ra + 1.0 / Network::ri));
        vg2 += (hv * part - 0.3 * ia * screenR - vg2) * 0.01;
        hv += (150.0 - 10.0e3 * ((hv - v) / Network::ra + (hv - vg2) / 330.0e3) - hv) * 0.01;
    }

    static constexpr double bias = -2.4, kneeV = 15.0, soft = 6.0;   ///< the filament lifted by R7, and half its own 2 V
    double fs = 48000, dt = 1.0 / 192000.0;
    Stage pre{47.0e3, 100.0e-12, 1.0e-6}, boost{220.0e3, 47.0e-12, 1.0e-6};
    Network net;
    cell::Doubler up;
    std::array<cell::Doubler, 1> up2;
    cell::Halver down, down2;
    double treble = 0.5, low = 0.5, level = 0.1, part = 0.4, screenR = 132.0e3;
    double inX = 0, inY = 0, c12 = 0, c16 = 0, c21 = 0, hv = 120, vg2 = 48, plateV = 100, gridV = bias, amps = 0;
};

}  // namespace k2d
