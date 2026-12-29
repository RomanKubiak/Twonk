// fit.cpp: fits the Metasonix cell's tube models (src/MIXER/METASONIX/Tubes.hpp) to their data sheets'
// points, and prints them as the header's constants, with how far each point lands.
//
//   g++ -O2 -std=c++20 -I../../src/MIXER/METASONIX -o /tmp/msfit fit.cpp && /tmp/msfit
//
// The points (scripture/brain/cells/metasonix.md has their sources): typical operating conditions,
// cut-off points, transconductances, and points read off the transfer curves (about 10 %).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

#include "Tubes.hpp"

using namespace ms;

// Nelder-Mead on log-parameters (all positive)
static std::vector<double> minimise(std::function<double(const std::vector<double>&)> f, std::vector<double> x0)
{
    const std::size_t n = x0.size();
    std::vector<std::vector<double>> s(n + 1, x0);
    for (auto& v : s[0]) v = std::log(v);
    for (std::size_t i = 1; i <= n; ++i) {
        for (auto& v : s[i]) v = std::log(v);
        s[i][i - 1] += 0.3;
    }
    auto F = [&](const std::vector<double>& l) {
        std::vector<double> x(n);
        for (std::size_t i = 0; i < n; ++i) x[i] = std::exp(l[i]);
        return f(x);
    };
    std::vector<double> fs(n + 1);
    for (std::size_t i = 0; i <= n; ++i) fs[i] = F(s[i]);
    for (int it = 0; it < 6000; ++it) {
        std::vector<std::size_t> o(n + 1);
        for (std::size_t i = 0; i <= n; ++i) o[i] = i;
        std::sort(o.begin(), o.end(), [&](auto a, auto b) { return fs[a] < fs[b]; });
        std::vector<double> c(n, 0.0);
        for (std::size_t i = 0; i < n; ++i)
            for (std::size_t j = 0; j < n; ++j) c[j] += s[o[i]][j] / n;
        auto at = [&](double t) { std::vector<double> p(n); for (std::size_t j = 0; j < n; ++j) p[j] = c[j] + t * (s[o[n]][j] - c[j]); return p; };
        auto r = at(-1.0);
        double fr = F(r);
        if (fr < fs[o[0]]) {
            auto e = at(-2.0);
            double fe = F(e);
            if (fe < fr) s[o[n]] = e, fs[o[n]] = fe; else s[o[n]] = r, fs[o[n]] = fr;
        } else if (fr < fs[o[n - 1]]) {
            s[o[n]] = r, fs[o[n]] = fr;
        } else {
            auto k = at(0.5);
            double fk = F(k);
            if (fk < fs[o[n]]) s[o[n]] = k, fs[o[n]] = fk;
            else
                for (std::size_t i = 1; i <= n; ++i) {
                    for (std::size_t j = 0; j < n; ++j) s[o[i]][j] = s[o[0]][j] + 0.5 * (s[o[i]][j] - s[o[0]][j]);
                    fs[o[i]] = F(s[o[i]]);
                }
        }
    }
    std::size_t b = static_cast<std::size_t>(std::min_element(fs.begin(), fs.end()) - fs.begin());
    std::vector<double> x(n);
    for (std::size_t i = 0; i < n; ++i) x[i] = std::exp(s[b][i]);
    return x;
}

static double sq(double x) { return x * x; }
static double lr(double a, double b) { return std::log(std::max(a, 1e-9) / std::max(b, 1e-9)); }

struct Pt { double g1, g2, p, ip, w; };   // volts, mA (plate), weight

template <class Tube> static double plateMa(const Tube& t, double g1, double g2, double p, int which = 2)
{
    double v[3] = {g1, g2, p}, i[3];
    t.currents(v, i);
    return i[which] * 1e3;
}

static void pentode(const char* name, Pentode t, std::vector<Pt> pts, std::vector<Pt> gms)
{
    auto cost = [&](const std::vector<double>& x) {
        Pentode u = t;
        u.mu = x[0], u.ex = x[1], u.kg = x[2], u.kp = x[3];
        if (u.ex < 1.1 || u.ex > 2.0) return 1e9;
        double c = 0;
        for (auto& q : pts) c += q.w * sq(lr(plateMa(u, q.g1, q.g2, q.p), q.ip));
        for (auto& q : gms) c += q.w * sq(lr(plateMa(u, q.g1 + 0.05, q.g2, q.p) - plateMa(u, q.g1 - 0.05, q.g2, q.p), q.ip * 0.1));
        return c;
    };
    auto x = minimise(cost, {t.mu, t.ex, t.kg, t.kp});
    t.mu = x[0], t.ex = x[1], t.kg = x[2], t.kp = x[3];
    std::printf("%s: Pentode{%.4g, %.4g, %.5g, %.4g, %.4g, %.3g, %.3g}  cost %.4f\n", name, t.mu, t.ex, t.kg, t.kp, t.kvb, t.screen, t.gc, cost(x));
    for (auto& q : pts) std::printf("   g1 %+6.2f g2 %5.0f p %5.0f: %8.3f mA (sheet %.3f)\n", q.g1, q.g2, q.p, plateMa(t, q.g1, q.g2, q.p), q.ip);
    for (auto& q : gms)
        std::printf("   gm at g1 %+5.2f: %6.0f umho (sheet %.0f)\n", q.g1, (plateMa(t, q.g1 + 0.05, q.g2, q.p) - plateMa(t, q.g1 - 0.05, q.g2, q.p)) * 1e4, q.ip * 1e3);
}

int main()
{
    // 6AU6A, pentode: three typical points (g1 from Rk and Ik), their gm, cut-off (10 uA)
    pentode("6AU6", tube::t6AU6,
            {{-1.065, 100, 100, 5.0, 4}, {-1.06, 125, 250, 7.6, 4}, {-1.01, 150, 250, 10.6, 4},
             {-4.2, 100, 100, 0.01, 0.3}, {-5.5, 125, 250, 0.01, 0.3}, {-6.5, 150, 250, 0.01, 0.3}},
            {{-1.065, 100, 100, 3.9, 2}, {-1.06, 125, 250, 4.5, 2}, {-1.01, 150, 250, 5.2, 2}});
    // 6AK5: Rk 180 at 10 mA, two plate voltages; gm; cut-off 10 uA at -8.5
    pentode("6AK5", tube::t6AK5,
            {{-1.8, 120, 120, 7.5, 4}, {-1.81, 120, 180, 7.7, 4}, {-8.5, 120, 120, 0.01, 0.3}},
            {{-1.8, 120, 120, 5.0, 2}, {-1.81, 120, 180, 5.1, 2}});
    // 6CY5 at Vp 125, Vg2 80: the transfer curve; gm 8000 at -1; 20 uA at -6
    pentode("6CY5", tube::t6CY5,
            {{0, 80, 125, 18, 2}, {-1, 80, 125, 10, 4}, {-2, 80, 125, 4, 2}, {-3, 80, 125, 1, 1}, {-6, 80, 125, 0.02, 0.3}},
            {{-1, 80, 125, 8.0, 2}});
    // 13Z10's beam power pentode, Vp = Vg2 = 250: the curve, gm 6500 at -8, cut-off about -20
    pentode("13Z10 pentode", tube::t13Z10p,
            {{0, 250, 250, 118, 1}, {-2, 250, 250, 93, 1}, {-4, 250, 250, 72, 1}, {-6, 250, 250, 52, 1}, {-8, 250, 250, 37, 3}, {-20, 250, 250, 0.1, 0.2}},
            {{-8, 250, 250, 6.5, 2}});

    {   // 6BQ7A: mu 38 kept; 9 mA at Vp 150, Rk 220; gm 6400; 100 uA at -6.5
        Triode t = tube::t6BQ7;
        auto ma = [](const Triode& u, double g, double p) { double v[2] = {g, p}, i[2]; u.currents(v, i); return i[1] * 1e3; };
        auto cost = [&](const std::vector<double>& x) {
            Triode u = t;
            u.ex = x[0], u.kg = x[1], u.kp = x[2];
            if (u.ex < 1.1 || u.ex > 2.0) return 1e9;
            return 4 * sq(lr(ma(u, -1.98, 150), 9)) + 2 * sq(lr((ma(u, -1.93, 150) - ma(u, -2.03, 150)) * 10, 6.4)) + 0.3 * sq(lr(ma(u, -6.5, 150), 0.1));
        };
        auto x = minimise(cost, {t.ex, t.kg, t.kp});
        t.ex = x[0], t.kg = x[1], t.kp = x[2];
        std::printf("6BQ7A: Triode{%.4g, %.4g, %.5g, %.4g, %.4g, %.3g}  cost %.4f\n", t.mu, t.ex, t.kg, t.kp, t.kvb, t.gc, cost(x));
        std::printf("   -1.98 V: %.2f mA (9), gm %.0f (6400), -6.5 V: %.3f mA (0.1)\n", ma(t, -1.98, 150), (ma(t, -1.93, 150) - ma(t, -2.03, 150)) * 1e4, ma(t, -6.5, 150));
    }

    // gated beams: plate current with the quadrature grid open, against the limiter grid
    auto gated = [](const char* name, GatedBeam t, double acc, double plate, std::vector<std::pair<double, double>> pts) {
        auto ma = [&](const GatedBeam& u, double g1) { double v[3] = {g1, acc, plate}, i[3]; u.currents(v, i); return i[2] * 1e3; };
        auto cost = [&](const std::vector<double>& x) {
            GatedBeam u = t;
            u.mu = x[0], u.xs = x[1], u.w = x[2], u.ka = x[3] * 1e-5;
            double c = 0;
            for (auto& [g, ip] : pts) c += sq(lr(ma(u, g), ip)) * (ip < 0.1 ? 0.2 : 1.0);
            return c;
        };
        auto x = minimise(cost, {t.mu, t.xs, t.w, t.ka * 1e5});
        t.mu = x[0], t.xs = x[1], t.w = x[2], t.ka = x[3] * 1e-5;
        std::printf("%s: GatedBeam{%.4g, %.4g, %.4g, %.4g, %.3g, %.3g, %.3g}  cost %.4f\n", name, t.mu, t.xs, t.w, t.ka, t.plate, t.kvb, t.gc, cost(x));
        for (auto& [g, ip] : pts) std::printf("   g1 %+5.2f: %.3f mA (sheet %.3f)\n", g, ma(t, g), ip);
    };
    gated("6BN6", tube::t6BN6, 60, 60, {{3, 3.4}, {1, 3.3}, {0, 2.75}, {-1, 1.65}, {-1.5, 0.95}, {-3, 0.02}});
    gated("13Z10 gated beam", tube::t13Z10g, 75, 135, {{5, 4.6}, {3, 4.45}, {1, 3.4}, {0, 2.6}, {-2, 0.9}, {-4, 0.02}});

    {   // 6AR8: the beam (both plates) against g1 at Vacc = Vp = 250, deflectors at 0
        SheetBeam t = tube::t6AR8;
        auto ma = [](const SheetBeam& u, double g1) { double v[6] = {g1, 250, 0, 0, 250, 250}, i[6]; u.currents(v, i); return (i[4] + i[5]) * 1e3; };
        std::vector<std::pair<double, double>> pts = {{0, 29}, {-2, 15}, {-3, 10.4}, {-5, 5}, {-9, 0.5}, {-14, 0.01}};
        auto cost = [&](const std::vector<double>& x) {
            SheetBeam u = t;
            u.mu = x[0], u.ex = x[1], u.kg = x[2], u.kp = x[3];
            if (u.ex < 1.1 || u.ex > 2.5) return 1e9;
            double c = 0;
            for (auto& [g, ip] : pts) c += sq(lr(ma(u, g), ip)) * (ip < 1 ? 0.2 : 1.0);
            c += 2 * sq(lr((ma(u, -2.95) - ma(u, -3.05)) * 10, 4.0));
            return c;
        };
        auto x = minimise(cost, {t.mu, t.ex, t.kg, t.kp});
        t.mu = x[0], t.ex = x[1], t.kg = x[2], t.kp = x[3];
        std::printf("6AR8: SheetBeam{%.4g, %.4g, %.5g, %.4g, %.3g, %.3g, %.3g, %.3g}  cost %.4f\n", t.mu, t.ex, t.kg, t.kp, t.acc, t.swing, t.kvb, t.gc, cost(x));
        for (auto& [g, ip] : pts) std::printf("   g1 %+5.1f: %.3f mA (sheet %.3f)\n", g, ma(t, g), ip);
        std::printf("   gm at -3: %.0f umho (4000)\n", (ma(t, -2.95) - ma(t, -3.05)) * 1e4);
        double v[6] = {-3, 250, 15, -15, 250, 250}, i[6];
        t.currents(v, i);
        std::printf("   deflectors +15/-15 at -3 V: %.2f / %.2f mA (the off plate under 1 mA)\n", i[4] * 1e3, i[5] * 1e3);
    }
}
