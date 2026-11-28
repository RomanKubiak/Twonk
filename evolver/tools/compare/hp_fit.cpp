// Fits a resonant highpass to the unit's harmonic gains (hp_lift, hp_lift2: runs 86 - 87).
// Static Highpass Filter s: biquad^n, Q qs, corner 8.1758 * 2^((b + st s) / 12). With Env 3 on it
// (amount a / 99 a unit): Q qm and the corner k semitones a unit further. Prints the best few.
#include <cmath>
#include <complex>
#include <cstdio>
#include <vector>
#include <algorithm>
struct P { int base; double amt; double g[3]; bool mod; };
static double hp(double f, double fc, double q, int n) {
    std::complex<double> s(0, f / fc);
    return 20 * std::log10(std::abs(std::pow(s * s / (s * s + s / q + 1.0), n)));
}
int main() {
    const double f0 = 130.81, bypass[3] = {-16.1, -22.3, -25.9};
    const double st1[13][3] = {{0,0,0},{-15.1,-22.0,-25.7},{-14.0,-21.7,-25.6},{-14.6,-21.9,-25.7},{-15.2,-22.1,-25.8},
        {-17.5,-22.7,-26.1},{-14.6,-21.7,-25.6},{-16.9,-22.1,-25.8},{-18.0,-22.7,-26.1},{-16.2,-21.9,-25.7},
        {-18.6,-22.2,-25.8},{-17.9,-21.9,-25.7},{-21.0,-22.1,-25.8}};
    const double e1[21][3] = {{0,0,0},{-9.7,-20.3,-25.0},{-10.0,-20.4,-25.0},{-9.2,-20.1,-24.9},{-10.8,-20.6,-25.1},
        {-11.2,-20.7,-25.2},{-11.5,-20.8,-25.2},{-13.4,-21.3,-25.5},{-13.8,-21.5,-25.5},{-14.2,-21.6,-25.6},
        {-11.8,-20.5,-25.0},{-13.7,-21.0,-25.3},{-14.1,-20.9,-25.2},{-13.2,-20.9,-25.2},{-15.1,-21.5,-25.5},
        {-14.2,-21.0,-25.2},{-14.5,-20.6,-25.1},{-15.0,-20.8,-25.2},{-17.3,-21.0,-25.3},{-16.4,-20.7,-25.2},{-16.9,-20.7,-25.1}};
    const int e20a[7] = {1, 3, 5, 7, 10, 15, 20};
    const double e20[7][3] = {{-35.1,-23.1,-25.5},{-37.4,-23.8,-25.4},{-37.8,-24.4,-25.3},{-41.0,-26.0,-25.7},
        {-42.2,-27.6,-25.9},{-48.9,-32.4,-27.0},{-53.5,-37.0,-29.2}};
    std::vector<P> d;
    for (int s = 1; s <= 12; s++) d.push_back({s, 0, {st1[s][0], st1[s][1], st1[s][2]}, false});
    d.push_back({20, 0, {-35.0, -23.5, -26.0}, false});
    for (int a = 1; a <= 20; a++) d.push_back({1, a / 99.0, {e1[a][0], e1[a][1], e1[a][2]}, true});
    for (int i = 0; i < 7; i++) d.push_back({20, e20a[i] / 99.0, {e20[i][0], e20[i][1], e20[i][2]}, true});
    // fixed from the plain fit: n 2, qs 0.85, b 38, st 1, k 50; the modulated Q rising at low corners
    struct R { double e; double q0, q1, pw; };
    std::vector<R> best;
    const int n = 2; const double qs = 0.85, b = 38, st = 1, k = 50;
    const auto qmod = [](double fc, double q0, double q1, double pw) { return q0 + q1 * std::pow(100.0 / fc, pw); };
    for (double q0 = 0.5; q0 <= 1.2; q0 += 0.025)
    for (double q1 = 0; q1 <= 3; q1 += 0.05)
    for (double pw = 0.5; pw <= 8; pw += 0.25) {
        double e = 0;
        for (const P& p : d) if (p.mod) {
            const double fc = 8.1758 * std::exp2((b + st * p.base + k * p.amt) / 12);
            for (int h = 0; h < 3; h++) { const double r = hp(f0 * (h + 1), fc, qmod(fc, q0, q1, pw), n) - (p.g[h] - bypass[h]); e += r * r; }
        }
        best.push_back({e, q0, q1, pw});
    }
    std::sort(best.begin(), best.end(), [](const R& x, const R& y) { return x.e < y.e; });
    for (int i = 0; i < 6; i++) std::printf("mod err %.1f  q0 %.3f q1 %.2f pw %.2f\n", best[i].e, best[i].q0, best[i].q1, best[i].pw);
    const R& r = best[0];
    for (const P& p : d) if (p.mod) {
        const double fc = 8.1758 * std::exp2((b + st * p.base + k * p.amt) / 12), q = qmod(fc, r.q0, r.q1, r.pw);
        std::printf("base %2d amt %4.1f  fc %5.0f q %.2f  unit %5.1f %5.1f %5.1f  fit %5.1f %5.1f %5.1f\n", p.base, p.amt * 99, fc, q,
            p.g[0] - bypass[0], p.g[1] - bypass[1], p.g[2] - bypass[2], hp(f0, fc, q, n), hp(2 * f0, fc, q, n), hp(3 * f0, fc, q, n));
    }
}
