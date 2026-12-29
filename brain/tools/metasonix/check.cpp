// check.cpp: runs the Metasonix cell's four boards (src/MIXER/METASONIX/Boards.cpp) beside ngspice on the
// same netlists (Net::spice writes them, the tubes as B-sources from the same templates):
//  - the DC operating point, node by node;
//  - a sine through each, the outputs' harmonics and how far the two waveforms differ;
//  - how long the cell's solver takes per second of audio.
//
//   g++ -O2 -std=c++20 -I../../src/MIXER/METASONIX -o /tmp/mscheck check.cpp ../../src/MIXER/METASONIX/Net.cpp ../../src/MIXER/METASONIX/Boards.cpp
//   /tmp/mscheck [board] [volts] [hz]
// Decks and ngspice's output go to /tmp/mscheck.d.
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include "Boards.hpp"

using namespace ms;

static const char* names[] = {"TX-1", "TX-2", "TM-1", "TM-7"};
static const double rate = 96000.0;

static std::string dir = "/tmp/mscheck.d";

static std::map<std::string, double> ngspiceOp(const std::string& netlist)
{
    std::ofstream(dir + "/op.cir") << "* op\n" << exHeader() << netlist << ".options gmin=1e-12\n.control\nop\nprint all > " << dir << "/op.txt\nquit\n.endc\n.end\n";
    std::system(("ngspice -b " + dir + "/op.cir > " + dir + "/op.log 2>&1").c_str());
    std::map<std::string, double> r;
    std::ifstream f(dir + "/op.txt");
    std::string line;
    while (std::getline(f, line)) {
        auto eq = line.find(" = ");
        if (eq == std::string::npos) continue;
        std::string name = line.substr(0, eq);
        while (!name.empty() && name.back() == ' ') name.pop_back();
        while (!name.empty() && name.front() == ' ') name.erase(0, 1);
        r[name] = std::atof(line.c_str() + eq + 3);
    }
    return r;
}

static std::vector<std::vector<double>> ngspiceTran(const std::string& netlist, double seconds, const std::vector<std::string>& probes)
{
    std::string list;
    for (auto& p : probes) list += " v(" + p + ")";
    std::ofstream(dir + "/tran.cir") << "* tran\n" << exHeader() << netlist << ".options method=trap reltol=1e-4 gmin=1e-12\n"
                                     << ".control\ntran " << 1.0 / rate << " " << seconds << " 0 " << 1.0 / rate << "\nlinearize" << list
                                     << "\nwrdata " << dir << "/tran.txt" << list << "\nquit\n.endc\n.end\n";
    std::system(("ngspice -b " + dir + "/tran.cir > " + dir + "/tran.log 2>&1").c_str());
    std::vector<std::vector<double>> cols(probes.size());
    std::ifstream f(dir + "/tran.txt");
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream s(line);
        for (auto& c : cols) {
            double t, v;
            if (s >> t >> v) c.push_back(v);
        }
    }
    return cols;
}

static double harmonic(const std::vector<double>& x, std::size_t from, double hz, int k)
{
    std::complex<double> acc = 0;
    const std::size_t n = x.size() - from;
    for (std::size_t i = from; i < x.size(); ++i) acc += x[i] * std::polar(1.0, -2 * M_PI * k * hz * static_cast<double>(i) / rate);
    return 20 * std::log10(std::abs(acc) * 2 / static_cast<double>(n) + 1e-12);
}

int main(int argc, char** argv)
{
    std::system(("mkdir -p " + dir).c_str());
    const int only = argc > 1 ? std::atoi(argv[1]) : -1;
    const double amp = argc > 2 ? std::atof(argv[2]) : 1.0;
    const double hz = argc > 3 ? std::atof(argv[3]) : 220.0;
    for (int m = 0; m < modelCount; ++m) {
        if (only >= 0 && m != only) continue;
        auto b = makeBoard(static_cast<Model>(m));
        Controls c;
        if (m == tm1) c.sw[1] = 1;   // the carrier from outside: a sine both sides can take
        if (const char* e = std::getenv("KNOBS")) {   // KNOBS=0.5,0.2,...: the model's knobs
            std::istringstream ks(e);
            std::string item;
            for (int k = 0; k < 6 && std::getline(ks, item, ','); ++k) c.knob[k] = std::atof(item.c_str());
        }
        if (const char* e = std::getenv("SWITCHES")) {   // SWITCHES=1,0: its switches
            std::istringstream ks(e);
            std::string item;
            for (int k = 0; k < 3 && std::getline(ks, item, ','); ++k) c.sw[k] = std::atoi(item.c_str());
        }
        b->apply(c);
        if (const char* e = std::getenv("SETTLED")) b->net.settled = std::atof(e);
        const bool ok = b->prepare(rate);
        std::printf("== %s (%d nodes) operating point %s\n", names[m], b->net.nodes(), ok ? "found" : "NOT FOUND");
        // the deck, with the input (and TM-1's deflectors) as sines
        const double carHz = 300.0, feed = 0.901 * 0.5 * 10.0;
        char sin[96], d1[96], d2[96];
        std::snprintf(sin, sizeof sin, "DC 0 SIN(0 %g %g)", amp, hz);
        std::snprintf(d2, sizeof d2, "DC 0 SIN(0 %g %g)", feed, carHz);
        std::snprintf(d1, sizeof d1, "DC 0 SIN(0 %g %g)", -feed, carHz);
        const std::string deck = b->deck().spice({{"in", sin}, {"defl1", d1}, {"defl2", d2}});
        std::ofstream(dir + "/" + names[m] + ".cir") << deck;
        auto op = ngspiceOp(deck);
        double worst = 0;
        std::string worstName;
        for (int k = 0; k < b->net.nodes(); ++k) {
            const std::string nm = b->net.nodeName(k);
            auto it = op.find(nm);
            if (it == op.end()) it = op.find("v(" + nm + ")");
            const double mine = b->net.v(k), theirs = it == op.end() ? NAN : it->second;
            std::printf("   %-8s %9.3f V   ngspice %9.3f\n", nm.c_str(), mine, theirs);
            if (std::fabs(mine - theirs) > worst) worst = std::fabs(mine - theirs), worstName = nm;
        }
        std::printf("   worst DC difference %.4f V at %s\n", worst, worstName.c_str());

        // the transient: 0.25 s, the last 0.1 s compared
        const double seconds = 0.25;
        const std::size_t frames = static_cast<std::size_t>(seconds * rate);
        std::vector<double> l(frames), r(frames);
        int fails = 0;
        std::vector<std::string> inner;   // PROBE=a,b,c: inner nodes, min and max both sides
        std::vector<int> innerIdx;
        std::vector<std::vector<double>> innerV;
        if (const char* e = std::getenv("PROBE")) {
            std::string list = e, item;
            std::istringstream ls(list);
            while (std::getline(ls, item, ','))
                for (int k = 0; k < b->net.nodes(); ++k)
                    if (b->net.nodeName(k) == item) inner.push_back(item), innerIdx.push_back(k);
            innerV.resize(inner.size());
        }
        auto t0 = std::chrono::steady_clock::now();
        for (std::size_t i = 0; i < frames; ++i) {
            const double t = static_cast<double>(i) / rate;
            Drive d;
            d.in = amp * std::sin(2 * M_PI * hz * t);
            d.carrier = 10.0 * std::sin(2 * M_PI * carHz * t);
            b->run(d, l[i], r[i]);
            for (std::size_t q = 0; q < inner.size(); ++q) innerV[q].push_back(b->net.v(innerIdx[q]));
        }
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        fails = b->net.takeFailures();
        std::printf("   solver: %.1f %% of a core for one channel at 96 kHz, %.2f iterations a sample, %lld rebuilds, %d samples unconverged\n", 100 * took / seconds, double(b->net.totalIterations) / double(b->net.totalSteps), b->net.reductions, fails);
        std::vector<std::string> probes;
        if (m == tx1) probes = {"out"};
        if (m == tx2) probes = {"main", "v3g1"};
        if (m == tm1) probes = {"outl", "outr"};
        if (m == tm7) probes = {"out", "v3g1"};
        auto ng = ngspiceTran(deck, seconds, probes);
        if (!inner.empty()) {
            auto ni = ngspiceTran(deck, seconds, inner);
            for (std::size_t q = 0; q < inner.size(); ++q) {
                auto mm = [](const std::vector<double>& v) { double lo = 1e9, hi = -1e9; for (std::size_t i = v.size() * 6 / 10; i < v.size(); ++i) lo = std::min(lo, v[i]), hi = std::max(hi, v[i]); return std::make_pair(lo, hi); };
                auto [a1, b1] = mm(innerV[q]);
                auto [a2, b2] = mm(ni[q]);
                auto hz = [&](const std::vector<double>& v, double lo, double hi) {   // rising crossings of the middle, a second
                    int n = 0;
                    const double mid = 0.5 * (lo + hi);
                    const std::size_t from = v.size() * 6 / 10;
                    for (std::size_t i = from + 1; i < v.size(); ++i) n += v[i - 1] < mid && v[i] >= mid;
                    return n / (static_cast<double>(v.size() - from) / rate);
                };
                std::printf("   %-8s cell %8.3f .. %8.3f (%6.1f Hz)   ngspice %8.3f .. %8.3f (%6.1f Hz)\n", inner[q].c_str(), a1, b1, hz(innerV[q], a1, b1), a2, b2, hz(ni[q], a2, b2));
            }
        }
        for (std::size_t p = 0; p < probes.size(); ++p) {
            std::vector<double> mine = p == 0 ? l : r;
            if (m == tm1) {   // the cell scales TM-1's outputs by the divider; the node is before it
                const double tap = 47e3 / (680e3 + 47e3);
                for (auto& v : mine) v /= tap;
            }
            auto& theirs = ng[p];
            const std::size_t n = std::min(mine.size(), theirs.size());
            if (n < frames / 2) { std::printf("   %s: ngspice gave %zu points\n", probes[p].c_str(), theirs.size()); continue; }
            mine.resize(n), theirs.resize(n);
            const std::size_t from = n - static_cast<std::size_t>(0.1 * rate);
            double e = 0, s = 0, pk = 0;
            for (std::size_t i = from; i < n; ++i) e += (mine[i] - theirs[i]) * (mine[i] - theirs[i]), s += theirs[i] * theirs[i], pk = std::max(pk, std::fabs(mine[i]));
            std::printf("   %-6s peak %7.3f V, difference %.1f dB under the signal\n", probes[p].c_str(), pk, 10 * std::log10(s / std::max(e, 1e-30)));
            std::printf("          harmonics (dB V)  cell:");
            for (int k = 1; k <= 5; ++k) std::printf(" %7.1f", harmonic(mine, from, hz, k));
            std::printf("\n                         ngspice:");
            for (int k = 1; k <= 5; ++k) std::printf(" %7.1f", harmonic(theirs, from, hz, k));
            std::printf("\n");
        }
    }
}
