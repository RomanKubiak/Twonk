// check.cpp: the valve cell's circuits (cells/valve/Stages.hpp) against ngspice, with the same tubes in both.
//
//   g++ -O2 -std=c++20 -pthread -I../../cells/valve -I../../cells/metasonix -o /tmp/vcheck check.cpp && /tmp/vcheck ../../cells/valve/tubes 6N1P 6N2P
//
// The filter: a saw of 110 Hz into it, at several cutoffs and resonances, its fourth stage's volts compared; and
// what it lets through, against ngspice's own .ac. The resonance's pair is a circuit of its own in the deck.
#include <cstdio>
#include <fstream>
#include <sstream>
#include <thread>

#include "Design.hpp"

using namespace valve;

static Tube load(const std::string& dir, const std::string& name)
{
    std::ifstream f(dir + "/" + name + ".tube");
    std::stringstream s;
    s << f.rdbuf();
    Tube t = parse(s.str());
    if (!t.error.empty()) std::printf("%s: %s\n", name.c_str(), t.error.c_str()), std::exit(1);
    return t;
}

static std::string device(const Tube& t, const std::string& name, const std::string& k, const std::string& g, const std::string& p, double share = 1.0)
{   // the plate's current and the screen's together: tied, as in the cell
    ms::Ex v[3], i[3];
    std::string sum;
    std::visit([&](const auto& m) {
        using T = std::decay_t<decltype(m)>;
        if constexpr (std::is_same_v<T, ms::Triode>) {
            v[0] = ms::Ex("V(" + g + "," + k + ")"), v[1] = ms::Ex("V(" + p + "," + k + ")");
            m.currents(v, i);
            sum = i[1].s;
        } else if constexpr (std::is_same_v<T, ms::Pentode> || std::is_same_v<T, ms::GatedBeam>) {
            v[0] = ms::Ex("V(" + g + "," + k + ")"), v[1] = v[2] = ms::Ex("V(" + p + "," + k + ")");
            m.currents(v, i);
            sum = i[1].s + "+" + i[2].s;
        }
    }, t.model);
    std::ostringstream o;
    o << "B_" << name << " " << p << " " << k << " I=" << share << "*(" << sum << ")\n";
    return o.str();
}

struct Trace { std::vector<double> t, v; double at(double x) const
{
    const auto it = std::lower_bound(t.begin(), t.end(), x);
    if (it == t.begin()) return v.front();
    if (it == t.end()) return v.back();
    const auto i = static_cast<std::size_t>(it - t.begin());
    const double a = (x - t[i - 1]) / (t[i] - t[i - 1]);
    return v[i - 1] + a * (v[i] - v[i - 1]);
} };

static Trace spice(const std::string& deck, const std::string& at)
{
    const std::string out = at + ".out";
    { std::ofstream f(at + ".cir"); f << deck; }
    std::remove(out.c_str());
    if (std::system(("ngspice -b " + at + ".cir > " + at + ".log 2>&1").c_str()) != 0) std::printf("  ngspice said no: %s.log\n", at.c_str());
    Trace r;
    std::ifstream f(out);
    for (double t, v; f >> t >> v;) r.t.push_back(t), r.v.push_back(v);
    return r;
}

/// @brief The table of the diodes' ring against the same net's .dc, its windings ideal.
static void ring(const std::string& dir, const std::string& name)
{
    const Tube tube = load(dir, name);
    const Diode d = std::get<Diode>(tube.model);
    Ring r;
    r.diodes(d, 0.0);
    std::vector<double> mine, theirs;
    for (const double carrier : {-1.0, -0.3, 0.1, 0.6, 1.5}) {
        const std::string file = "/tmp/valve_ring" + name;
        std::ostringstream o;
        o.precision(12);
        // h: half the first winding's volts; w: half the second's. Each source carries its half's current, and the
        // other side of the winding gets the mean of the two
        o << "ring\nVC car 0 " << 2.0 * carrier << "\nRT car tap 300\nVIN src 0 0\nE1 a tap h 0 1\nE2 tap b h 0 1\nE3 hs 0 src 0 0.5\nRS hs h 600\nF1 h 0 E1 -0.5\nF2 h 0 E2 -0.5\n"
          << "E4 c 0 w 0 1\nE5 e 0 w 0 -1\nF3 0 w E4 0.5\nF4 0 w E5 -0.5\nRL w 0 2200\nD1 a c dd\nD2 c b dd\nD3 b e dd\nD4 e a dd\n"
          << ".model dd d(is=" << d.is << " n=" << d.n << " rs=" << d.rs << ")\n.options reltol=1e-6 gmin=1e-15\n.control\ndc VIN -1.6 1.6 0.05\nset wr_singlescale\nset wr_vecnames=0\nwrdata " << file << ".out v(w)\nquit\n.endc\n.end\n";
        const Trace ref = spice(o.str(), file);
        for (std::size_t i = 0; i < ref.t.size(); ++i) mine.push_back(static_cast<double>(r.next(static_cast<float>(ref.t[i]), static_cast<float>(carrier)))), theirs.push_back(2.0 * ref.v[i]);
    }
    double mm = 0.0, tt = 0.0, mt = 0.0;   // the table is brought to a level: a factor between them
    for (std::size_t i = 0; i < mine.size(); ++i) mm += mine[i] * mine[i], tt += theirs[i] * theirs[i], mt += mine[i] * theirs[i];
    const double k = mt / tt;
    std::printf("%s ring: %zu points, times %.3f, difference %.1f dB under it\n", name.c_str(), mine.size(), k, 10.0 * std::log10(mm / (mm - k * mt + 1e-30)));
}

/// @brief A pair's table against the same two tubes on their tail.
static void pair(const std::string& dir, const std::string& name)
{
    const Tube tube = load(dir, name);
    Pair q;
    q.make(tube, pairParts(tube), 0.0);
    if (!tube.triode()) return;   // its screen has a supply of its own, which device() does not draw
    const double grid = tube.grid(1.0);
    for (const double supply : {1.0, 0.75, 0.3, 0.16}) {   // of its usual
    const Rail rail = Rail::at(supply);
    double e = 0.0, s = 0.0;
    for (const double share : {0.02, 0.1, 0.3, 0.6, 1.0}) {
        const std::string file = "/tmp/valve_pair" + name;
        std::ostringstream o;
        o.precision(12);
        const Parts& p = q.parts;
        o << "pair\n" << ms::exHeader() << "VB b 0 " << p.supply * supply << "\nVX x 0 0\nE1 g1 0 x 0 0.5\nE2 g2 0 x 0 -0.5\n" << device(tube, "1", "k", "g1", "p") << device(tube, "2", "k", "g2", "q")
          << "BG1 g1 k I=" << grid << "*max(V(g1,k),0)^1.5\nBG2 g2 k I=" << grid << "*max(V(g2,k),0)^1.5\n"
          << "R1 b p " << p.load << "\nR2 b q " << p.load << "\nIT k 0 " << 2.0 * p.current * share << "\n.nodeset v(k)=" << -q.rest << " v(p)=" << 0.9 * p.supply * supply << " v(q)=" << 0.9 * p.supply * supply
          << "\n.options reltol=1e-6 abstol=1e-13\n.control\ndc VX " << -3.0 * p.swing << " " << 3.0 * p.swing << " " << 0.1 * p.swing << "\nset wr_singlescale\nset wr_vecnames=0\nwrdata " << file << ".out v(q)-v(p)\nquit\n.endc\n.end\n";
        const Trace ref = spice(o.str(), file);
        if (ref.t.size() < 50) std::printf("%s pair: nothing from ngspice\n", name.c_str());
        for (std::size_t i = 0; i < ref.t.size(); ++i) {
            const double y = ref.v[i] / (2.0 * p.load * p.current), d = static_cast<double>(q.at(static_cast<float>(ref.t[i]), static_cast<float>(std::sqrt(share)), rail, 0.0f)) - y;
            e += d * d, s += y * y;
        }
    }
    std::printf("%s pair at %3.0f V: difference %.1f dB under it\n", name.c_str(), q.parts.supply * supply, 10.0 * std::log10(s / (e + 1e-30)));
    }
}

int main(int argc, char** argv)
{
    if (argc < 4) return 1;
    {
        std::vector<std::thread> each;
        for (const char* n : {"1N34A", "1N4148", "BAT41"}) each.emplace_back(ring, std::string(argv[1]), std::string(n));
        for (const char* n : {"6N1P", "6N2P", "ECC83", "ECC82", "ECC88", "NUTUBE"}) each.emplace_back(pair, std::string(argv[1]), std::string(n));
        for (std::thread& t : each) t.join();
    }
    const Tube tube = load(argv[1], argv[2]), amp = load(argv[1], argv[3]);
    Followers f;
    f.make(tube, ladderParts(tube));
    Pair back;
    back.make(amp, pairParts(amp), 0.0);
    std::printf("%s ladder: %.0f V, %.3g mA at most, %.3g nF, swing %.3g V, cutoff up to %.0f Hz\n", tube.name.c_str(), f.parts.supply, f.parts.current * 1e3, f.parts.cap * 1e9, f.parts.swing, f.top);
    std::printf("%s resonance: %.0f V, %.3g mA, %.3g k, swing %.3g V, gain %.3g\n", amp.name.c_str(), back.parts.supply, back.parts.current * 1e3, back.parts.load / 1e3, back.parts.swing, back.gain);
    const double push = 1.6 * back.parts.swing / f.parts.swing;
    // each case with an ngspice of its own, at once
    const std::vector<std::array<double, 4>> cases{{300, 0, 0.3, 0.06}, {1000, 0, 1.0, 0.06}, {1000, 3, 0.3, 0.06}, {1000, 3, 1.5, 0.06}, {5000, 2, 1.0, 0.06}, {80, 1, 1.0, 0.2}, {800, 5.5, 0.2, 0.06}};
    const auto run = [&](std::size_t index) {
        const auto [cutoff, k, level, seconds] = cases[index];
        const std::string file = "/tmp/valve_check" + std::to_string(index);
        const double amps = f.current(static_cast<float>(std::log2(cutoff / Followers::lowest)));
        std::ostringstream d;
        d.precision(12);
        d << "ladder\n" << ms::exHeader() << "VB b 0 " << f.parts.supply << "\nVS b2 0 " << back.parts.supply << "\n"
          << "VIN in 0 PULSE(" << -level * f.parts.swing << " " << level * f.parts.swing << " 0 9.0809e-3 1e-5 1e-9 9.0909e-3)\n"
          << "EF fb 0 VALUE={" << k << "*V(q2,q1)/" << back.parts.load * 2.0 * back.parts.current * back.gain * push << "}\n"
          << "EA a0 0 VALUE={0.5*(V(in)-V(fb))}\nEB c0 0 VALUE={-0.5*(V(in)-V(fb))}\n";
        for (int i = 0; i < 4; ++i) {
            const auto a = "a" + std::to_string(i), b = "a" + std::to_string(i + 1), c = "c" + std::to_string(i), e = "c" + std::to_string(i + 1);
            const double own = amps * (1.0 + 0.004 * (i - 1));
            d << device(tube, "1" + std::to_string(i), b, a, "b") << device(tube, "2" + std::to_string(i), e, c, "b") << "I1" << i << " " << b << " 0 " << own << "\nI2" << i << " " << e << " 0 " << own
              << "\nC" << i << " " << b << " " << e << " " << f.parts.cap << "\n";
        }
        d << "EP g1 0 VALUE={0.5*" << push << "*V(a4,c4)}\nEQ g2 0 VALUE={-0.5*" << push << "*V(a4,c4)}\n"
          << device(amp, "R1", "t", "g1", "q1") << device(amp, "R2", "t", "g2", "q2") << "IT t 0 " << 2.0 * back.parts.current << "\nRL1 b2 q1 " << back.parts.load << "\nRL2 b2 q2 " << back.parts.load << "\n"
          << ".option method=trap reltol=1e-4 abstol=1e-12 vntol=1e-6\n.control\ntran 4u " << seconds << " 0 4u\nset wr_singlescale\nset wr_vecnames=0\noption numdgt=9\nwrdata " << file << ".out v(a4)-v(c4)\nquit\n.endc\n.end\n";
        const Trace ref = spice(d.str(), file);
        if (ref.t.size() < 100) { std::printf("%5.0f Hz k %.1f: nothing from ngspice\n", cutoff, k); return; }
        for (const double rate : {96000.0, 384000.0}) {
            Ladder l;
            l.prepare(rate);
            const int n = static_cast<int>(seconds * rate);
            double e = 0.0, s = 0.0, peak = 0.0, mean = 0.0, refMean = 0.0;
            std::vector<double> a, b;
            for (int i = 0; i < n; ++i) {
                const double t = (i + 1) / rate, ph = std::fmod(t, 9.0909e-3);
                const double x = ph < 9.0809e-3 ? 2.0 * ph / 9.0809e-3 - 1.0 : 1.0 - 2.0 * (ph - 9.0809e-3) / 1e-5;
                const double y = l.run(f, back, level * f.parts.swing * std::max(x, -1.0), k, amps).four;
                if (t > 0.6 * seconds) a.push_back(y), b.push_back(ref.at(t)), mean += y, refMean += b.back();
            }
            mean /= static_cast<double>(a.size()), refMean /= static_cast<double>(a.size());
            for (std::size_t i = 0; i < a.size(); ++i) {
                const double y = a[i] - mean, z = b[i] - refMean;
                e += (y - z) * (y - z), s += z * z, peak = std::max(peak, std::fabs(z));
            }
            if (k > 4.5) {   // it sings by itself, and not in step: how high, and how loud
                const auto of = [&](const std::vector<double>& v, double m, double& hz, double& rms) {
                    double first = -1.0, latest = 0.0, square = 0.0;
                    int n0 = 0;
                    for (std::size_t i = 1; i < v.size(); ++i) {
                        square += (v[i] - m) * (v[i] - m);
                        if (v[i - 1] < m && v[i] >= m) { latest = static_cast<double>(i) - (v[i] - m) / (v[i] - v[i - 1]); if (first < 0.0) first = latest; else ++n0; }
                    }
                    hz = n0 / (latest - first) * rate, rms = std::sqrt(square / static_cast<double>(v.size()));
                };
                double h1, r1, h2, r2;
                of(a, mean, h1, r1), of(b, refMean, h2, r2);
                std::printf("%5.0f Hz k %.1f sings at %3.0f kHz: %.1f Hz, ngspice's %.1f; %+.2f dB beside it\n", cutoff, k, rate / 1000, h1, h2, 20 * std::log10(r1 / r2));
                continue;
            }
            std::printf("%5.0f Hz k %.1f level %.1f at %3.0f kHz: peak %7.3f V, difference %6.1f dB under it, %.2f solves a stage\n", cutoff, k, level, rate / 1000, peak, 10 * std::log10(s / (e + 1e-30)), l.iterations / (4.0 * n));
        }
    };
    std::vector<std::thread> each;
    for (std::size_t i = 0; i < cases.size(); ++i) each.emplace_back(run, i);
    for (std::thread& t : each) t.join();
}
