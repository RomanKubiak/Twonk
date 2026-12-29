// fit: the FILTER cell's POLIVOKS (src/MIXER/FILTER/Polivoks.hpp) against ngspice runs of the Polivoks
// filter's circuit (core.cir). For each case it writes a deck, runs ngspice in batch, reads its LP and
// BP back at 96 kHz (the rate the cell runs the model at) and runs the model on the same input:
//
//   - the cutoff against FRQ, small signal (an AC run: where LP turns 90 degrees);
//   - sines from 0.5 to 10 V through it at four resonances: the level of each harmonic, both ways;
//   - the resonance pot at its foot: the oscillation's frequency and level.
//
// `fit` alone prints the comparison at the model's figures; `fit --sweep` tries the input pair's
// span (Circuit::linear) over a range and prints the error of each. Needs ngspice; run from here:
//   g++ -O2 -std=c++20 -I../../src/MIXER/FILTER -o /tmp/pvfit fit.cpp && /tmp/pvfit
#include "Polivoks.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr double rate = 96000.0;
const std::string dir = "/tmp/pvfit.d";

/// @brief ngspice's answer: what the deck's `wrdata` or `meas` wrote.
std::string spice(const std::string& name, const std::string& body)
{
    const std::string deck = dir + "/" + name + ".cir", log = dir + "/" + name + ".log";
    std::ofstream(deck) << "* " << name << "\n" << body << ".end\n";
    const std::string cmd = "ngspice -b " + deck + " > " + log + " 2>&1";
    if (std::system(cmd.c_str()) != 0) std::fprintf(stderr, "ngspice failed: %s\n", log.c_str());
    std::ifstream in(log);
    std::stringstream all;
    all << in.rdbuf();
    return all.str();
}

std::string head(double frq, double alpha)
{
    char b[256];
    std::snprintf(b, sizeof b, ".param FRQ=%.6g ALPHA=%.6g\n.include %s/core.cir\n", frq, alpha, std::getenv("PWD"));
    return b;
}

/// @brief The cutoff at FRQ, small signal: where LP (inverted) passes 90 degrees.
double cutoffAt(double frq, double alpha = 1.0)
{
    const std::string out = spice("ac", head(frq, alpha) + "Vin audio 0 dc 0 ac 1\n.control\nac dec 200 0.5 100k\n"
                                        "let ph = 180/pi*cph(v(lp))\nmeas ac f0 when ph=90\nquit\n.endc\n");
    const std::size_t at = out.find("f0");
    if (at == std::string::npos) return -1.0;
    const std::size_t eq = out.find('=', at);
    return std::atof(out.c_str() + eq + 1);
}

struct Run {
    std::vector<double> lp, bp;
};

/// @brief The circuit: a sine of @p volts at @p hz (0: a 1 ms nudge, to start it oscillating) for @p seconds.
Run circuit(double frq, double alpha, double volts, double hz, double seconds)
{
    char src[160];
    if (hz > 0) std::snprintf(src, sizeof src, "Vin audio 0 sin(0 %.6g %.6g)\n", volts, hz);
    else std::snprintf(src, sizeof src, "Vin audio 0 pwl(0 0 0.1m 0.2 1m 0.2 1.1m 0)\n");
    char ctl[256];
    std::snprintf(ctl, sizeof ctl, ".options reltol=1e-4\n.control\ntran %.9g %.6g 0 %.9g\nlinearize v(lp) v(bp)\nwrdata %s/tran.txt v(lp) v(bp)\nquit\n.endc\n",
                  1.0 / rate, seconds, 0.5 / rate, dir.c_str());
    spice("tran", head(frq, alpha) + src + ctl);
    Run r;
    std::ifstream in(dir + "/tran.txt");
    double t0, l, t1, b;
    while (in >> t0 >> l >> t1 >> b) r.lp.push_back(l), r.bp.push_back(b);
    return r;
}

Run model(double cutoff, double reso, double volts, double hz, std::size_t frames, double linear)
{
    polivoks::Filter f;
    f.circuit.linear = linear;
    f.set(cutoff, reso, rate);
    Run r;
    for (std::size_t i = 0; i < frames; ++i) {
        const double t = i / rate;
        const double x = hz > 0 ? volts * std::sin(2 * M_PI * hz * t) : (t < 0.1e-3 ? 0.2 * t / 0.1e-3 : t < 1e-3 ? 0.2 : t < 1.1e-3 ? 0.2 * (1.1e-3 - t) / 0.1e-3 : 0.0);
        double l, b;
        f.tick(x, l, b);
        r.lp.push_back(l), r.bp.push_back(b);
    }
    return r;
}

/// @brief The level of harmonic @p k of @p hz in the last half of @p v (a DFT over whole periods).
double harmonic(const std::vector<double>& v, double hz, int k)
{
    const std::size_t period = static_cast<std::size_t>(std::lround(rate / hz));
    const std::size_t n = (v.size() / 2 / period) * period, from = v.size() - n;
    double re = 0, im = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const double a = 2 * M_PI * hz * k * (from + i) / rate;
        re += v[from + i] * std::cos(a), im += v[from + i] * std::sin(a);
    }
    return 2.0 * std::hypot(re, im) / static_cast<double>(n);
}

/// @brief An oscillation's frequency and peak in the last half of @p v.
void oscillation(const std::vector<double>& v, double& hz, double& peak)
{
    const std::size_t from = v.size() / 2;
    std::vector<double> ups;
    peak = 0.0;
    for (std::size_t i = from + 1; i < v.size(); ++i) {
        peak = std::max(peak, std::fabs(v[i]));
        if (v[i - 1] < 0.0 && v[i] >= 0.0) ups.push_back(i - 1 + v[i - 1] / (v[i - 1] - v[i]));
    }
    hz = ups.size() > 2 ? rate * static_cast<double>(ups.size() - 1) / (ups.back() - ups.front()) : 0.0;
}

double db(double v) { return 20.0 * std::log10(std::max(v, 1e-9)); }

}  // namespace

int main(int argc, char** argv)
{
    std::system(("mkdir -p " + dir).c_str());
    const bool sweep = argc > 1 && std::strcmp(argv[1], "--sweep") == 0;

    // the cutoff against FRQ: the circuit's own range
    std::printf("FRQ    cutoff (circuit)\n");
    double f9 = 0;
    for (double frq = 0; frq <= 12.0; frq += 1.5) {
        const double hz = cutoffAt(frq);
        std::printf("%4.1f V  %9.1f Hz\n", frq, hz);
        if (frq == 9.0) f9 = hz;
    }
    // ... and against the resonance pot: the cutoff moves with it a little
    std::printf("\nresonance pot at FRQ 9 V: cutoff, circuit vs model (the 90 degree point)\n");
    for (double reso : {0.0, 0.5, 0.8}) {
        const double hz = cutoffAt(9.0, 1.0 - reso);
        std::printf("  reso %.1f: %8.1f Hz\n", reso, hz);
    }

    // large signals: the harmonics of LP and BP, both ways
    struct Case { double frq, reso, volts, hz; };
    const Case cases[] = {{9, 0.0, 0.5, 220}, {9, 0.0, 2, 220}, {9, 0.0, 5, 220}, {9, 0.0, 10, 220},
                          {9, 0.6, 2, 220},  {9, 0.6, 5, 220}, {9, 0.9, 2, 220}, {9, 0.9, 5, 220},
                          {7, 0.0, 5, 110},  {7, 0.8, 5, 110}, {11, 0.5, 5, 440}, {11, 0.9, 1, 440}};
    std::vector<Run> spiceRuns;
    std::vector<double> cutoffs;
    const auto t0 = std::chrono::steady_clock::now();
    double simulated = 0;
    for (const Case& c : cases) {
        cutoffs.push_back(cutoffAt(c.frq, 1.0 - c.reso));
        spiceRuns.push_back(circuit(c.frq, 1.0 - c.reso, c.volts, c.hz, 0.25));
        simulated += 0.25;
    }
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("\nngspice: %.2f s of audio simulated in %.1f s (%.0fx slower than real time)\n", simulated, took, took / simulated);

    const auto compare = [&](double linear, bool print) {
        double err = 0;
        if (print) std::printf("\n case              out  harmonics 1..5 in dB: circuit / model\n");
        for (std::size_t i = 0; i < std::size(cases); ++i) {
            const Case& c = cases[i];
            // the model at the circuit's small-signal cutoff with the pot at its top (what CUTOFF names)
            const Run m = model(cutoffAt(c.frq), c.reso, c.volts, c.hz, spiceRuns[i].lp.size(), linear);
            for (int o = 0; o < 2; ++o) {
                const auto& s = o == 0 ? spiceRuns[i].lp : spiceRuns[i].bp;
                const auto& w = o == 0 ? m.lp : m.bp;
                if (print) std::printf(" FRQ %4.1f r%.1f %4.1fV %s ", c.frq, c.reso, c.volts, o == 0 ? "LP" : "BP");
                for (int k = 1; k <= 5; ++k) {
                    const double a = db(harmonic(s, c.hz, k)), b = db(harmonic(w, c.hz, k));
                    if (a > -60) err += std::fabs(a - b) * (k == 1 ? 3.0 : 1.0);
                    if (print) std::printf(" %6.1f/%6.1f", a, b);
                }
                if (print) std::printf("\n");
            }
        }
        return err;
    };
    if (sweep) {
        for (double linear = 0.05; linear <= 0.30001; linear += 0.0125) std::printf("linear %.4f V: error %.1f\n", linear, compare(linear, false));
        return 0;
    }
    polivoks::Circuit nominal;
    std::printf("\nerror at the nominal span (%.4f V): %.1f\n", nominal.linear, compare(nominal.linear, true));

    // the resonance pot at its foot: it oscillates
    std::printf("\nself-oscillation (reso 1, no input but a nudge): circuit vs model\n");
    for (double frq : {6.0, 9.0, 11.0}) {
        const Run s = circuit(frq, 0.0, 0, 0, 0.4);
        const Run m = model(cutoffAt(frq), 1.0, 0, 0, s.lp.size(), nominal.linear);
        double hs, ps, hm, pm;
        oscillation(s.lp, hs, ps);
        oscillation(m.lp, hm, pm);
        std::printf("  FRQ %4.1f: %8.1f Hz %5.2f V  /  %8.1f Hz %5.2f V\n", frq, hs, ps, hm, pm);
    }
    // where on the pot it starts to oscillate: the circuit, then the model at its negative damping
    std::printf("\nonset: the resonance where it starts (a nudge grown past 1 V in 0.3 s)\n");
    for (double frq : {6.0, 9.0, 11.0}) {
        double lo = 0.8, hi = 1.0;   // lo: still quiet, hi: oscillating
        for (int k = 0; k < 7; ++k) {
            const double mid = 0.5 * (lo + hi);
            const Run s = circuit(frq, 1.0 - mid, 0, 0, 0.3);
            double h, p;
            oscillation(s.lp, h, p);
            (p > 1.0 ? hi : lo) = mid;
        }
        std::printf("  FRQ %4.1f: reso %.4f\n", frq, 0.5 * (lo + hi));
    }
    (void)f9;
    return 0;
}
