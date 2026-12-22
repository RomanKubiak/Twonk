#pragma once

#include <algorithm>
#include <cmath>

/// @file Polivoks.hpp
/// @brief The FILTER cell's POLIVOKS: the Polivoks synthesizer's filter, from its circuit (the board
///        as clarionut/Polivoks_filter draws it) and fitted to ngspice runs of that circuit
///        (brain/tools/polivoks: core.cir, fit.cpp; scripture/brain/cells/filter.md).
///
/// Two programmable op amps (K140UD12, a uA776) are its integrators: run open loop, each one's
/// input pair turns the voltage at its input into a current that charges its compensation capacitor,
/// both scaled by the programming current the exponential converter sinks. So each integrator goes
/// through the pair's tanh, linear over a few volts only at the inputs' dividers (47k into 1k), and
/// the filter's grit comes from there: the louder the input, the slower the integrators slew.
///
///   U2A (inverting):   d bp / dt = -w1 * A1 * tanh((in + lp + rho * bp) / A1)
///   U3A:               d lp / dt =  w2 * A2 * tanh(bp / A2)
///
/// rho is the resonance pot (BP at its top, its wiper through 47k into U2A's input): at its top the
/// most damping (a Q of one), at its foot none, and the filter oscillates. Both op amps' outputs stop
/// at the rails. Units: volts. Each integrator's sample is solved by the trapezoidal rule with its
/// tanh taken as a gain at the last sample's input (Mystran's fixed pivot), twice.
namespace polivoks {

/// @brief The circuit's figures (Polivoks filter.kicad_sch) and what the fit made of the rest.
struct Circuit {
    static constexpr double rIn = 47000.0, rDown = 1000.0, rPot = 100000.0;
    static constexpr double k1 = (1.0 / rIn) / (1.0 / rDown + 3.0 / rIn);   ///< U2A's divider, of each 47k input
    static constexpr double k3 = rDown / (rIn + rDown);                      ///< U3A's: 47k into 1k
    static constexpr double rail = 10.95;                                    ///< +-12 V, less the output stage: where the circuit stops
    double linear = 0.1034;   ///< the input pair's span (4 VT: two junctions a side); the fit agreed
    /// @brief The op amps' lag as negative damping, at cutoff @p hz: their input pairs' inner
    ///        transistors run on nanoamps and fall behind, the more so the higher it is tuned. Fitted
    ///        to where the circuit starts to oscillate: reso 0.966 at 229 Hz, 0.940 at 1.57 kHz,
    ///        0.921 at 5.5 kHz.
    static double lag(double hz) { return std::max(0.0, 0.0266 * std::log10(std::max(hz, 1.0)) - 0.0318); }
};

class Filter {
public:
    /// @brief The cutoff (where the low pass turns 90 degrees) and the resonance pot (0 its top: the
    ///        most damping; 1 its foot), at @p rate.
    void set(double hz, double reso, double rate)
    {
        const double gc = std::tan(M_PI * std::min(hz, 0.45 * rate) / rate);
        const double ratio = std::sqrt(Circuit::k3 / k1Now(reso));   // U3A runs that much faster than U2A
        g1 = gc / ratio, g2 = gc * ratio;
        const double alpha = 1.0 - std::clamp(reso, 0.0, 1.0);        // where the wiper is: 1 at BP
        const double rth = alpha * (1.0 - alpha) * Circuit::rPot;       // the pot's own resistance seen from its wiper
        rho = alpha * Circuit::rIn / (Circuit::rIn + rth) - Circuit::lag(hz);   // the wiper's share, through R9 and the pot
        a1 = circuit.linear / k1Now(reso), a2 = circuit.linear / Circuit::k3;
    }
    void reset() { s1 = s2 = bp = lp = 0.0; }
    /// @brief One sample of @p in (volts): the low pass (inverted, as U3A gives it) and the band pass.
    void tick(double in, double& lowOut, double& bandOut)
    {
        double b = bp, l = lp;
        for (int pass = 0; pass < 2; ++pass) {
            const double t1 = gain((in + l + rho * b) / a1), t2 = gain(b / a2);
            const double G1 = g1 * t1, G2 = g2 * t2;
            b = (s1 - G1 * (in + s2)) / (1.0 + G1 * rho + G1 * G2);
            b = std::clamp(b, -Circuit::rail, Circuit::rail);
            l = std::clamp(s2 + G2 * b, -Circuit::rail, Circuit::rail);
        }
        bp = b, lp = l;
        s1 = 2.0 * bp - s1, s2 = 2.0 * lp - s2;
        if (!std::isfinite(s1) || !std::isfinite(s2)) reset();
        lowOut = lp, bandOut = bp;
    }
    Circuit circuit;

private:
    /// @brief tanh(x) / x: what the pair passes of x
    static double gain(double x)
    {
        const double ax = std::fabs(x);
        return ax < 1e-6 ? 1.0 - x * x / 3.0 : std::tanh(ax) / ax;
    }
    /// @brief U2A's divider: its R9 meets the pot's wiper, whose resistance adds to it
    static double k1Now(double reso)
    {
        const double alpha = 1.0 - std::clamp(reso, 0.0, 1.0);
        const double r9 = Circuit::rIn + alpha * (1.0 - alpha) * Circuit::rPot;
        return (1.0 / Circuit::rIn) / (1.0 / Circuit::rDown + 2.0 / Circuit::rIn + 1.0 / r9);
    }

    double g1 = 0.1, g2 = 0.1, rho = 1.0, a1 = 5.0, a2 = 5.0;
    double s1 = 0.0, s2 = 0.0, bp = 0.0, lp = 0.0;
};

}  // namespace polivoks
