#include "Boards.hpp"

#include <algorithm>
#include <cmath>

namespace ms {

namespace {

constexpr double open = 1e12;   ///< a switch's open contact, a jack with nothing in it

/// @brief A pot as two resistors about its wiper's node.
struct Pot {
    int upper = 0, lower = 0;   // resistor handles: top to wiper, wiper to bottom
    double ohms = 100e3;
    void make(Net& n, int top, int wiper, int bottom, double r)
    {
        ohms = r;
        upper = n.resistor(top, wiper, r * 0.5);
        lower = n.resistor(wiper, bottom, r * 0.5);
    }
    /// @brief @p t: the wiper's place, 0 at the bottom, 1 at the top (the taper already applied).
    void set(Net& n, double t) const
    {
        t = linear(t);
        n.setResistor(upper, std::max(1.0, ohms * (1.0 - t)));
        n.setResistor(lower, std::max(1.0, ohms * t));
    }
};

/// @brief A pot between two fixed voltages (each through a resistor), its wiper taken as a source
///        behind its Thevenin resistance: no node of its own.
struct Divider {
    int src = 0, res = 0;
    double ohms = 100e3, rTop = 0.0, rBottom = 0.0;
    void make(Net& n, const char* name, int into, double pot, double upper, double lower, double series)
    {
        ohms = pot, rTop = upper, rBottom = lower;
        src = n.source(name, 0.0);
        res = n.resistor(src, into, series + 1.0);
        extra = series;
    }
    void set(Net& n, double t, double vTop, double vBottom) const
    {
        t = linear(t);
        const double up = rTop + ohms * (1.0 - t) + 1.0, down = rBottom + ohms * t + 1.0;
        n.setSource(src, (vTop * down + vBottom * up) / (up + down));
        n.setResistor(res, up * down / (up + down) + extra);
    }
    double extra = 0.0;
};

double clip(double v, double rail) { return std::clamp(v, -rail, rail); }

// ---------------------------------------------------------------------------------------------
// TX-1. Knobs: LEVEL, GRIND, STRANGLE, POUND. Switch 0: SUCKBASS.

class Tx1 final : public Board {
public:
    Tx1()
    {
        Net& n = net;
        bp = n.source("bplus", supply());
        in = n.source("in", 0.0);
        cv = n.source("cv", 0.0);
        const int g2 = n.node("v2g1"), s2 = n.node("v2g2"), k2 = n.node("v2k"), p2 = n.node("v2p");
        const int a = n.node("c3"), g1a = n.node("v1ag1"), c4 = n.node("c4"), k1a = n.node("v1ak"), p1 = n.node("v1ap");
        const int sNode = n.node("v1aacc"), d = n.node("v1bg2"), gb = n.node("v1bg1"), kb = n.node("v1bk");
        const int ns = n.node("neon"), o1 = n.node("c6"), lw = n.node("level");
        out = n.node("out");
        level.make(n, in, lw, gnd, 500e3);
        n.resistor(lw, g2, 1e3);                                         // R1
        n.tube("v2", tube::t6AU6, {k2, g2, s2, p2});                      // 12AU6, g3 on the cathode
        n.resistor(bp, s2, 1e6), n.capacitor(s2, gnd, 220e-9);            // R2, C1
        n.resistor(k2, gnd, 2.7e3), n.capacitor(k2, gnd, 100e-6);         // R4, C2
        n.resistor(bp, p2, 220e3);                                       // R3
        n.capacitor(p2, a, 220e-9), n.resistor(a, gnd, 1e6);              // C3, R8
        n.resistor(a, g1a, 470e3);                                       // R5
        grind.make(n, c4, g1a, gnd, 100e3);                              // GRIND: ground at its top, C4 at its foot
        n.capacitor(c4, sNode, 220e-9);                                  // C4
        n.tube("v1a", tube::t13Z10g, {k1a, g1a, sNode, p1});              // the gated beam, g3 on the accelerator
        n.resistor(k1a, gnd, 220.0);                                     // R6
        n.resistor(bp, p1, 15e3);                                        // R7 (10k to 22k)
        lamp = n.neon("ds1", p1, ns, Neon{});
        strangle = n.resistor(ns, gnd, 125e3);                           // STRANGLE, 250k as a rheostat
        c6 = n.capacitor(p1, o1, 220e-9);                                // C6 (or SUCKBASS's)
        n.resistor(o1, out, 220e3), n.resistor(out, gnd, 47e3);           // R16, R17
        n.tube("v1b", tube::t13Z10p, {kb, gb, d, sNode});                 // the beam power pentode
        n.resistor(bp, sNode, 10e3);                                     // R9
        n.resistor(sNode, d, 100e3), n.resistor(d, gnd, 100e3);           // R14, R15
        n.resistor(kb, gnd, 470.0);                                      // R13
        cvIn = n.resistor(cv, gb, 100e3);                                // R10 from the CV jack
        pound.make(n, "pound", gb, 100e3, 0.0, 220e3, 100e3);             // POUND between +12 V and R12 to -12 V, R11
    }
    double supply() const override { return 100.0; }
    void apply(const Controls& c) override
    {
        net.setSource(bp, supply() * c.bplus);
        level.set(net, audio(c.knob[0]));
        grind.set(net, c.knob[1]);
        net.setResistor(strangle, 1.0 + 250e3 * linear(c.knob[2]));
        pound.set(net, c.knob[3], 12.0, -12.0);
        net.setCapacitor(c6, c.sw[0] ? 4.7e-9 : 220e-9);                // SUCKBASS: the small cap (127 Hz)
        net.setResistor(cvIn, c.cvPatched ? 100e3 : open);
    }
    void run(const Drive& d, double& l, double& r) override
    {
        net.setSource(in, d.in);
        net.setSource(cv, d.cv);
        net.step();
        l = r = net.v(out);
    }
    double glow() const override { return std::clamp(net.neonCurrent(lamp) / 1e-3, 0.0, 1.0); }

private:
    int bp, in, cv, out, lamp, strangle, c6, cvIn;
    Pot level, grind;
    Divider pound;
};

// ---------------------------------------------------------------------------------------------
// TX-2. Knobs: LEVEL, REAM, SCREW, FIST.

class Tx2 final : public Board {
public:
    Tx2()
    {
        Net& n = net;
        bp = n.source("bplus", supply());
        in = n.source("in", 0.0);
        const int n1 = n.node("r23"), g1 = n.node("v1g1"), k1 = n.node("v1k"), acc1 = n.node("v1acc"), p1 = n.node("v1p");
        const int g2 = n.node("v2g1"), k2 = n.node("v2k"), acc2 = n.node("v2acc"), p2 = n.node("v2p");
        const int k3 = n.node("v3k"), a3 = n.node("v3acc"), p3 = n.node("v3p"), t1 = n.node("t1"), t2 = n.node("t2");
        g3 = n.node("v3g1");
        o = n.node("main");
        n.resistor(in, n1, 1e6);                                          // R23
        level.make(n, n1, g1, gnd, 500e3);                                // VR1
        n.tube("v1", tube::t6BN6, {k1, g1, acc1, p1});
        n.resistor(k1, gnd, 470.0), n.capacitor(k1, gnd, 47e-6);           // R2, C1
        n.resistor(bp, p1, 56e3);                                         // R5
        fist.make(n, "fist", acc1, 100e3, 0.0, 220e3, 0.0);               // VR2 from B+, R8 under it
        n.capacitor(p1, g2, 100e-9), n.resistor(g2, gnd, 1e6);             // C2, R1
        n.tube("v2", tube::t6BN6, {k2, g2, acc2, p2});
        n.resistor(k2, gnd, 470.0), n.capacitor(k2, gnd, 47e-6);           // R3, C3
        n.resistor(bp, p2, 56e3);                                         // R6
        ream.make(n, "ream", acc2, 100e3, 0.0, 220e3, 0.0);               // VR3, R9
        n.capacitor(p2, g3, 100e-9), n.resistor(g3, gnd, 1e6);             // C5, R10
        n.resistor(g3, gnd, 47e3);                                        // R17, the AUX output's load
        n.tube("v3", tube::t6BN6, {k3, g3, a3, p3});
        n.resistor(k3, gnd, 470.0), n.capacitor(k3, gnd, 47e-6);           // R4, C4
        n.resistor(bp, p3, 56e3);                                         // R7
        n.resistor(bp, a3, 10e3), n.capacitor(a3, gnd, 20e-9);             // R12, C7
        n.resistor(g3, t1, 100e3), n.resistor(t1, a3, 100e3);              // R14, R13
        n.capacitor(t1, gnd, 10e-9);                                      // C8
        n.capacitor(g3, t2, 22e-9), n.capacitor(t2, a3, 22e-9);            // C9, C10
        screw = n.resistor(t2, gnd, 50e3);                                // R15 SCREW
        ldr = n.resistor(t2, gnd, 10e6);                                  // U1's cell
        n.capacitor(p3, o, 100e-9), n.resistor(o, gnd, 100e3);             // C6, R11
    }
    double supply() const override { return 120.0; }
    void apply(const Controls& c) override
    {
        const double b = supply() * c.bplus;
        net.setSource(bp, b);
        level.set(net, audio(c.knob[0]));
        ream.set(net, c.knob[1], b, 0.0);
        net.setResistor(screw, 1.0 + 100e3 * linear(c.knob[2]));
        fist.set(net, c.knob[3], b, 0.0);
        patched = c.cvPatched;
    }
    void run(const Drive& d, double& l, double& r) override
    {
        // the vactrol: the LED through R16 (100R), the cell's resistance following its light,
        // fast to brighten (about 2.5 ms) and slow to darken (about 35 ms), as a VTL5C3 does
        const double ma = patched ? std::max(0.0, (d.cv - 1.8) / 100.0) * 1e3 : 0.0;
        const double target = std::log(ma > 0.01 ? std::min(10e6, 2e3 * std::pow(ma / 10.0, -0.75)) : 10e6);
        const double tau = target < logR ? 0.0025 : 0.035;
        logR += (target - logR) * (1.0 - std::exp(-1.0 / (tau * rateHz)));
        if (++count >= 16) {   // the matrix rebuilt every 16 samples, not every one
            count = 0;
            net.setResistor(ldr, std::exp(logR));
        }
        net.setSource(in, d.in);
        net.step();
        l = net.v(o);
        r = net.v(g3);
    }
    double glow() const override { return std::clamp((std::log(10e6) - logR) / std::log(10e6 / 2e3), 0.0, 1.0); }

private:
    int bp, in, g3, o, screw, ldr;
    Pot level;
    Divider ream, fist;
    double logR = std::log(10e6);
    int count = 0;
    bool patched = false;
};

// ---------------------------------------------------------------------------------------------
// TM-1. Knobs: LEVEL, PULSE TUNE, BEAM SCREEN, CARRIER TUNE, CARRIER LEVEL. Switch 0: RANGE (LOW),
// switch 1: the carrier from outside.
//
// The 6BQ7 pair (a cathode-coupled multivibrator, V2) is regenerative: every edge of it is a long
// Newton run through the whole board, which cost more than a Pi 4 core. The cell therefore drives
// its grid (the node R20 and C2 hang from) with the waveform the full netlist gives there,
// tabulated against PULSE TUNE (tools/metasonix pscan): the frequency, the two levels, the duty,
// the edges' time constant, and above 0.375, where the pair stops, its resting voltage. What is
// lost is V3's plate pulling the pair's timing through C2 (2.2 nF). The full netlist, pair and
// all, is still built (deck()), for ngspice.

class Tm1 final : public Board {
    struct Handles {
        int bp = 0, in = 0, vca = 0, d1 = 0, d2 = 0, oL = 0, oR = 0, vcaIn = 0, nb = 0;
        Pot level;
        Divider tune, beam;
    };

    static void build(Net& n, Handles& h, bool pair)
    {
        h.bp = n.source("bplus", 50.0);
        h.in = n.source("in", 0.0);
        h.vca = n.source("vca", 0.0);
        h.d1 = n.source("defl1", 0.0);
        h.d2 = n.source("defl2", 0.0);
        h.nb = pair ? n.node("v2bg") : n.source("pulse", 0.0);
        const int g3 = n.node("v3g1"), k3 = n.node("v3k"), s3 = n.node("v3g2"), p3 = n.node("v3p");
        const int r20 = n.node("r20"), j = n.node("j4"), r21 = n.node("r21"), acc = n.node("v1acc");
        const int k1 = n.node("v1k"), p1 = n.node("v1p1"), p2 = n.node("v1p2");
        h.oL = n.node("outl"), h.oR = n.node("outr");
        h.level.make(n, h.in, g3, gnd, 2.5e6);                                // VR1
        n.tube("v3", tube::t6CY5, {k3, g3, s3, p3});
        n.resistor(k3, gnd, 2.7e3), n.capacitor(k3, gnd, 100e-6);              // R2, C1
        n.resistor(h.bp, s3, 1e6), n.resistor(s3, gnd, 100e3);                 // R3, R4: the screen when the jack is empty
        n.capacitor(s3, gnd, 220e-9);                                         // C3
        h.vcaIn = n.resistor(h.vca, s3, open);                                // J2's tip
        n.resistor(h.bp, p3, 220e3);                                          // R1
        n.capacitor(p3, h.nb, 2.2e-9);                                        // C2
        if (pair) {
            const int kc = n.node("v2k"), pb = n.node("v2bp"), pa = n.node("v2ap"), na = n.node("v2ag");
            n.tube("v2b", tube::t6BQ7, {kc, h.nb, pb});
            n.tube("v2a", tube::t6BQ7, {kc, na, pa});
            n.resistor(kc, gnd, 10e3);                                        // R5
            n.resistor(h.bp, pb, 33e3), n.resistor(h.bp, pa, 10e3);            // R7, R6
            n.resistor(h.bp, na, 1e6), n.capacitor(pb, na, 100e-9);           // R8, C4
            // the 6BQ7's own capacitances (grid to cathode 2.85 pF, grid to plate 1.15 pF) and the
            // wiring's at its plates: the pair's edges take time, as on the bench
            for (auto [g, p] : {std::pair{h.nb, pb}, std::pair{na, pa}}) {
                n.capacitor(g, kc, 2.85e-12);
                n.capacitor(g, p, 1.15e-12);
                n.capacitor(p, gnd, 10e-12);
            }
            h.tune.make(n, "pulse", h.nb, 100e3, 47e3, r17, 100e3);           // VR2 between R18 and R17, R19
        }
        n.resistor(h.nb, r20, 100e3), n.capacitor(r20, j, 100e-9);            // R20, C7
        n.resistor(j, gnd, 47e3);                                             // R22
        n.resistor(j, r21, 100e3), n.capacitor(r21, acc, 100e-9);             // R21, C8
        h.beam.make(n, "beam", acc, 100e3, 0.0, 2e6, 0.0);                    // VR3, R23
        n.resistor(p3, gnd, 1e6);                                             // R9: the 6AR8's grid is V3's plate
        n.tube("v1", tube::t6AR8, {k1, p3, acc, h.d1, h.d2, p1, p2});
        n.resistor(k1, gnd, 2.7e3);                                           // R12
        n.resistor(h.bp, p1, 220e3), n.resistor(h.bp, p2, 220e3);              // R11 (pin 9), R10 (pin 8)
        n.capacitor(p1, h.oL, 100e-9), n.resistor(h.oL, gnd, 680e3 + 47e3);    // C5, R13 into R16
        n.capacitor(p2, h.oR, 100e-9), n.resistor(h.oR, gnd, 680e3 + 47e3);    // C6, R15 into R14
    }

public:
    /// @brief R17 under PULSE TUNE. The drawing has 360k and says it may need changing: with it
    ///        both the 6BQ7's grids sit in grid current and the pair never switches. With 47k it
    ///        free-runs, 36 to 340 Hz, over the knob's lower 3/8 and rests above.
    static constexpr double r17 = 47e3;

    Tm1()
    {
        build(net, a, false);
        build(whole, w, true);
    }
    double supply() const override { return 50.0; }
    const Net& deck() const override { return whole; }
    void apply(const Controls& c) override
    {
        const double b = supply() * c.bplus;
        net.setSource(a.bp, b);
        whole.setSource(w.bp, b);
        a.level.set(net, audio(c.knob[0]));
        w.level.set(whole, audio(c.knob[0]));
        a.beam.set(net, c.knob[2], b, 0.0);
        w.beam.set(whole, c.knob[2], b, 0.0);
        w.tune.set(whole, c.knob[1], b, 0.0);
        pulseShape(c.knob[1], b / 50.0);
        tuneR = 1e3 + 100e3 * (1.0 - audio(c.knob[3]));   // VR4 with R24: clockwise is higher
        carrierLevel = linear(c.knob[4]);
        cap = c.sw[0] ? 5e-6 : 220e-9;                    // RANGE: C9, or C12 and C13 back to back
        outside = c.sw[1] != 0;
        net.setResistor(a.vcaIn, c.cvPatched ? 100.0 : open);
        whole.setResistor(w.vcaIn, c.cvPatched ? 100.0 : open);
    }
    bool prepare(double rate) override
    {
        rateHz = rate;
        edge = 1.0 - std::exp(-1.0 / (40e-6 * rate));   // the pair's grid moves with about 40 us
        pulseV = rest;
        net.setSource(a.nb, pulseV);
        return net.prepare(rate);
    }
    void run(const Drive& d, double& l, double& r) override
    {
        // A1A: a Schmitt trigger (R25 / R26) charging C9 through R24 + VR4, its output slewing at
        // the LM1458's 0.5 V/us between its rails; A1B inverts it
        const double thresh = opOut * 10e3 / 110e3;
        if (high && capV > thresh) high = false;
        else if (!high && capV < thresh) high = true;
        const double slew = 0.5e6 / rateHz;
        opOut = std::clamp((high ? rail : -rail), opOut - slew, opOut + slew);
        capV += (opOut - capV) * (1.0 - std::exp(-1.0 / (tuneR * cap * rateHz)));
        const double car = outside ? clip(d.carrier, rail) : opOut;
        const double feed = 0.901 * carrierLevel;   // R29 into R30 and VR5's 100k: the dual pot's wipers
        // V2: the pair's grid, high for duty of each period, resting when it does not run
        double target = rest;
        if (pulseRate > 0.0) {
            phase += pulseRate / rateHz;
            phase -= std::floor(phase);
            target = phase < duty ? hiV : loV;
        }
        pulseV += (target - pulseV) * edge;
        net.setSource(a.nb, pulseV);
        net.setSource(a.d2, feed * car);              // VR5A to pin 1
        net.setSource(a.d1, -feed * car);             // VR5B, from A1B, to pin 2
        net.setSource(a.in, d.in);
        net.setSource(a.vca, d.cv);
        net.step();
        const double tap = 47e3 / (680e3 + 47e3);
        l = net.v(a.oL) * tap;
        r = net.v(a.oR) * tap;
    }
    double carrierHz() const override { return outside ? 0.0 : 1.0 / (2.0 * tuneR * cap * std::log(1.2)); }
    double pulseHz() const override { return pulseRate; }

private:
    /// @brief V2's grid from the full netlist at B+ 50 V (R17 47k), PULSE TUNE in steps of 1/16:
    ///        {Hz, low V, high V, duty}; past the table it rests at 15.16 V rising 1.76 V a turn.
    void pulseShape(double k, double scale)
    {
        static constexpr double table[][4] = {
            {36.0, 7.28, 10.62, 0.28}, {44.0, 7.43, 11.53, 0.23}, {64.0, 7.57, 12.48, 0.22},
            {160.0, 7.71, 13.61, 0.23}, {188.0, 7.84, 14.27, 0.21}, {338.0, 7.99, 14.74, 0.19},
        };
        constexpr int rows = 6;
        rest = (15.16 + 1.76 * (k - 0.375)) * scale;
        const double x = k * 16.0;
        if (x >= rows) {
            pulseRate = 0.0;
            return;
        }
        const int i = std::min(static_cast<int>(x), rows - 2);
        const double t = std::min(x - i, 1.0);
        auto mix = [&](int col) { return table[i][col] + (table[i + 1][col] - table[i][col]) * t; };
        pulseRate = table[i][0] * std::pow(table[i + 1][0] / table[i][0], t);   // geometric, as the rate goes
        loV = mix(1) * scale;
        hiV = mix(2) * scale;
        duty = mix(3);
    }
    Handles a, w;
    Net whole;
    double tuneR = 50e3, cap = 220e-9, carrierLevel = 0.5, capV = 0.0, opOut = 10.5;
    double pulseRate = 0.0, loV = 7.5, hiV = 12.0, duty = 0.2, rest = 15.3, phase = 0.0, pulseV = 15.3, edge = 0.1;
    static constexpr double rail = 10.5;
    bool high = true, outside = false;
};

// ---------------------------------------------------------------------------------------------
// TM-7. Knobs: SCROTUM, MEGA SCROTUM, SCROTUM UP YA ASS. Switch 0: DOUBLE SCROTUM, 1: SMASH.

class Tm7 final : public Board {
public:
    Tm7()
    {
        Net& n = net;
        bp = n.source("bplus", supply());
        in = n.source("in", 0.0);
        cv = n.source("cv", 0.0);
        const int c2 = n.node("c2"), g1 = n.node("v1g1"), vb = n.node("vr1b"), k1 = n.node("v1k"), s1 = n.node("v1g2"), p1 = n.node("v1p");
        const int m = n.node("vr2"), g2 = n.node("v2g1"), k2 = n.node("v2k"), s2 = n.node("v2g2"), p2 = n.node("v2p");
        const int k3 = n.node("v3k"), acc3 = n.node("v3acc"), p3 = n.node("v3p"), c17 = n.node("c17");
        n3 = n.node("v3g1");
        o = n.node("out");
        n.capacitor(in, c2, 47e-9);                                       // C2 (R1 across the input jack)
        scrotum.make(n, c2, g1, vb, 100e3);                               // VR1
        n.resistor(vb, gnd, 470e3);                                       // R4
        n.tube("v1", tube::t6AK5, {k1, g1, s1, p1});
        n.resistor(k1, gnd, 2.7e3), n.capacitor(k1, gnd, 47e-6);           // R7, C7
        n.resistor(bp, s1, 470e3), n.capacitor(s1, gnd, 47e-9);            // R5, C4
        n.resistor(bp, p1, 220e3);                                        // R6
        n.capacitor(p1, m, 47e-9);                                        // C8
        mega.make(n, m, g2, gnd, 100e3);                                  // VR2
        n.tube("v2", tube::t6AK5, {k2, g2, s2, p2});
        n.resistor(k2, gnd, 2.7e3), n.capacitor(k2, gnd, 47e-6);           // R10, C12
        n.resistor(bp, s2, 1e6);                                          // R3
        cvIn = n.resistor(cv, s2, open);                                  // R2 from the CV jack
        n.resistor(bp, p2, 220e3);                                        // R9
        n.capacitor(p2, n3, 47e-9), n.resistor(n3, gnd, 1e6);              // C14, R11
        twice = n.capacitor(n3, g1, 0.0);                                 // C9 through SW1
        n.tube("v3", tube::t6BN6, {k3, n3, acc3, p3});
        n.resistor(k3, gnd, 100.0);                                       // R13
        up.make(n, "upya", acc3, 100e3, 0.0, 1e6, 0.0);                    // VR3, R14
        n.resistor(bp, p3, 100e3);                                        // R12
        n.capacitor(p3, c17, 47e-9);                                      // C17
        n.resistor(c17, gnd, 100e6);                                      // (keeps C17 tied when SMASH is off)
        fromV3 = n.resistor(c17, o, 1e6);                                 // SW2 and R16
        fromV2 = n.resistor(n3, o, open);
        n.resistor(o, gnd, 470e3);                                        // R17
    }
    double supply() const override { return 50.0; }
    void apply(const Controls& c) override
    {
        const double b = supply() * c.bplus;
        net.setSource(bp, b);
        scrotum.set(net, linear(c.knob[0]));
        mega.set(net, audio(c.knob[1]));
        up.set(net, c.knob[2], b, 0.0);
        net.setCapacitor(twice, c.sw[0] ? 500e-12 : 0.0);
        net.setResistor(fromV3, c.sw[1] ? 1e6 : open);
        net.setResistor(fromV2, c.sw[1] ? open : 1e6);
        net.setResistor(cvIn, c.cvPatched ? 360e3 : open);
    }
    void run(const Drive& d, double& l, double& r) override
    {
        net.setSource(in, d.in);
        net.setSource(cv, d.cv);
        net.step();
        l = clip(net.v(o), 10.5);    // A1A
        r = clip(net.v(n3), 10.5);   // A1B: OTHER OUT
    }

private:
    int bp, in, cv, n3, o, twice, fromV3, fromV2, cvIn;
    Pot scrotum, mega;
    Divider up;
};

}  // namespace

std::unique_ptr<Board> makeBoard(Model m)
{
    switch (m) {
    case tx1: return std::make_unique<Tx1>();
    case tx2: return std::make_unique<Tx2>();
    case tm1: return std::make_unique<Tm1>();
    default: return std::make_unique<Tm7>();
    }
}

}  // namespace ms
