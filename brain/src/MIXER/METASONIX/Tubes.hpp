#pragma once

/// @file Tubes.hpp
/// @brief The tubes of the Metasonix units, each written once as a template over its number type:
///        evaluated with @ref ms::Dual it gives the currents and their slopes for the board's Newton
///        solve (Net.hpp); evaluated with @ref ms::Ex it writes the same equations as an ngspice
///        B-source expression, so the deck ngspice runs (tools/metasonix) is the model the cell runs.
///
/// Every function is smooth (no branches on the voltages): softplus where a current has to stay
/// positive, so Newton and ngspice both see continuous slopes.
///
/// The figures they are fitted to come from the tubes' data sheets (scripture/brain/cells/metasonix.md
/// lists them with their sources; tools/metasonix/fit.cpp does the fitting):
///  - Pentode: Koren's form on the screen, E = Vg2/kp ln(1 + exp(kp (1/mu + Vg1/Vg2))), the cathode's
///    current E^ex/kg split between plate and screen by a share and the plate's knee (atan). The
///    grid's push stops at the cathode's potential: past it the grid takes the current (Koren's
///    form would otherwise send a positive grid's current to a screen at 0 V, or under it).
///  - Triode: Koren's triode.
///  - GatedBeam: the 6BN6 and the 13Z10's discriminator section, with the quadrature grid tied to the
///    accelerator as every Metasonix unit wires it: the limiter grid opens a gate (cut off a few volts
///    under the cathode, saturated a volt or two over it, shifted by the accelerator's voltage over
///    mu), the beam through it rises as the accelerator's voltage to the 3/2, and the plate takes its
///    share past the knee; the rest lands on the accelerator and the quadrature grid.
///  - SheetBeam: the 6AR8. The beam as a pentode's on its accelerator, split between the two plates
///    by the deflectors' difference (tanh), each plate with its knee.
/// Grid current, where a grid goes positive: gc Vgk^1.5.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ms {

constexpr double pi = 3.14159265358979323846;

// ---------------------------------------------------------------------------------------------
// The number types

/// @brief A value with its slopes against N voltages (forward-mode differentiation).
template <int N>
struct Dual {
    double v = 0.0;
    std::array<double, N> d{};
    Dual() = default;
    Dual(double x) : v(x) {}   // NOLINT: a constant, no slopes
    static Dual var(double x, int i)
    {
        Dual r(x);
        r.d[static_cast<std::size_t>(i)] = 1.0;
        return r;
    }
    /// @brief f(this), given f's value and slope there.
    Dual chain(double f, double df) const
    {
        Dual r(f);
        for (int i = 0; i < N; ++i) r.d[static_cast<std::size_t>(i)] = df * d[static_cast<std::size_t>(i)];
        return r;
    }
};
template <int N> Dual<N> operator+(Dual<N> a, const Dual<N>& b) { a.v += b.v; for (int i = 0; i < N; ++i) a.d[i] += b.d[i]; return a; }
template <int N> Dual<N> operator-(Dual<N> a, const Dual<N>& b) { a.v -= b.v; for (int i = 0; i < N; ++i) a.d[i] -= b.d[i]; return a; }
template <int N> Dual<N> operator-(Dual<N> a) { a.v = -a.v; for (int i = 0; i < N; ++i) a.d[i] = -a.d[i]; return a; }
template <int N> Dual<N> operator*(const Dual<N>& a, const Dual<N>& b)
{
    Dual<N> r(a.v * b.v);
    for (int i = 0; i < N; ++i) r.d[i] = a.d[i] * b.v + a.v * b.d[i];
    return r;
}
template <int N> Dual<N> operator/(const Dual<N>& a, const Dual<N>& b)
{
    const double q = a.v / b.v;
    Dual<N> r(q);
    for (int i = 0; i < N; ++i) r.d[i] = (a.d[i] - q * b.d[i]) / b.v;
    return r;
}
template <int N> Dual<N> operator+(Dual<N> a, double b) { a.v += b; return a; }
template <int N> Dual<N> operator+(double b, Dual<N> a) { a.v += b; return a; }
template <int N> Dual<N> operator-(Dual<N> a, double b) { a.v -= b; return a; }
template <int N> Dual<N> operator-(double b, const Dual<N>& a) { return -a + b; }
template <int N> Dual<N> operator*(Dual<N> a, double b) { a.v *= b; for (auto& x : a.d) x *= b; return a; }
template <int N> Dual<N> operator*(double b, Dual<N> a) { return a * b; }
template <int N> Dual<N> operator/(Dual<N> a, double b) { return a * (1.0 / b); }

/// @brief exp, log, atan and tanh to about 1e-9 relative, several times faster than the C
///        library's here (the tubes are evaluated some hundred thousand times a second each).
namespace fast {
inline double exp(double x)
{
    x = x < -700.0 ? -700.0 : x > 700.0 ? 700.0 : x;
    const double k = std::nearbyint(x * 1.4426950408889634);
    const double r = (x - k * 0.6931471803691238) - k * 1.9082149292705877e-10;   // |r| <= ln2 / 2
    double p = 1.0 + r * (1.0 + r * (0.5 + r * (1.0 / 6 + r * (1.0 / 24 + r * (1.0 / 120 + r * (1.0 / 720 + r * (1.0 / 5040 + r * (1.0 / 40320))))))));
    std::uint64_t bits = static_cast<std::uint64_t>(static_cast<std::int64_t>(k) + 1023) << 52;
    double scale;
    std::memcpy(&scale, &bits, sizeof scale);
    return p * scale;
}
/// @brief ln x for x > 0.
inline double log(double x)
{
    std::uint64_t bits;
    std::memcpy(&bits, &x, sizeof x);
    int e = static_cast<int>((bits >> 52) & 0x7ff) - 1023;
    bits = (bits & 0x000fffffffffffffULL) | 0x3ff0000000000000ULL;   // the mantissa, in [1, 2)
    double m;
    std::memcpy(&m, &bits, sizeof m);
    if (m > 1.4142135623730951) m *= 0.5, ++e;
    const double t = (m - 1.0) / (m + 1.0), t2 = t * t;   // |t| <= 0.1716
    const double l = 2.0 * t * (1.0 + t2 * (1.0 / 3 + t2 * (1.0 / 5 + t2 * (1.0 / 7 + t2 * (1.0 / 9 + t2 * (1.0 / 11))))));
    return l + e * 0.6931471805599453;
}
inline double atan(double x)
{
    const bool neg = x < 0.0;
    if (neg) x = -x;
    const bool inv = x > 1.0;
    if (inv) x = 1.0 / x;
    double base = 0.0;
    if (x > 0.2679491924311228) {   // tan(pi / 12): atan x = pi / 6 + atan((x sqrt3 - 1) / (x + sqrt3))
        x = (x * 1.7320508075688772 - 1.0) / (x + 1.7320508075688772);
        base = 0.5235987755982988;
    }
    const double x2 = x * x;
    double a = base + x * (1.0 - x2 * (1.0 / 3 - x2 * (1.0 / 5 - x2 * (1.0 / 7 - x2 * (1.0 / 9 - x2 * (1.0 / 11 - x2 / 13))))));
    if (inv) a = 1.5707963267948966 - a;
    return neg ? -a : a;
}
inline double tanh(double x)
{
    const double ax = x < 0.0 ? -x : x;
    if (ax < 1e-4) return x;
    const double t = 1.0 - 2.0 / (exp(2.0 * ax) + 1.0);
    return x < 0.0 ? -t : t;
}
}  // namespace fast

/// @brief ln(1 + e^x), written to stay finite and precise far out on both sides.
inline double softplusOf(double x)
{
    if (x > 36.0) return x;
    if (x < -15.0) { const double e = fast::exp(x); return e - 0.5 * e * e; }
    return fast::log(1.0 + fast::exp(x));
}
inline double logisticOf(double x) { return x > 36.0 ? 1.0 : 1.0 / (1.0 + fast::exp(-x)); }

template <int N> Dual<N> softplus(const Dual<N>& x) { return x.chain(softplusOf(x.v), logisticOf(x.v)); }
template <int N> Dual<N> atan(const Dual<N>& x) { return x.chain(fast::atan(x.v), 1.0 / (1.0 + x.v * x.v)); }
template <int N> Dual<N> tanh(const Dual<N>& x) { const double t = fast::tanh(x.v); return x.chain(t, 1.0 - t * t); }
template <int N> Dual<N> sqrt(const Dual<N>& x) { const double s = std::sqrt(x.v); return x.chain(s, 0.5 / s); }
/// @brief x^e for x > 0.
template <int N> Dual<N> pow(const Dual<N>& x, double e)
{
    if (x.v <= 0.0) return x.chain(0.0, 0.0);
    const double p = e == 1.5 ? x.v * std::sqrt(x.v) : fast::exp(e * fast::log(x.v));
    return x.chain(p, e * p / x.v);
}
inline double softplus(double x) { return softplusOf(x); }
inline double pow(double x, double e) { return x <= 0.0 ? 0.0 : e == 1.5 ? x * std::sqrt(x) : fast::exp(e * fast::log(x)); }
inline double atan(double x) { return fast::atan(x); }
inline double tanh(double x) { return fast::tanh(x); }
using std::sqrt;

/// @brief An expression, as ngspice's B-sources write it.
struct Ex {
    std::string s;
    Ex() : s("0") {}
    Ex(const char* t) : s(t) {}            // NOLINT
    Ex(std::string t) : s(std::move(t)) {} // NOLINT
    Ex(double x)                           // NOLINT
    {
        char b[40];
        std::snprintf(b, sizeof b, "%.10g", x);
        s = x < 0 ? std::string("(") + b + ")" : b;
    }
};
inline Ex bin(const Ex& a, const char* op, const Ex& b) { return Ex("(" + a.s + op + b.s + ")"); }
inline Ex operator+(const Ex& a, const Ex& b) { return bin(a, "+", b); }
inline Ex operator-(const Ex& a, const Ex& b) { return bin(a, "-", b); }
inline Ex operator*(const Ex& a, const Ex& b) { return bin(a, "*", b); }
inline Ex operator/(const Ex& a, const Ex& b) { return bin(a, "/", b); }
inline Ex operator-(const Ex& a) { return Ex("(-" + a.s + ")"); }
inline Ex operator+(const Ex& a, double b) { return a + Ex(b); }
inline Ex operator+(double b, const Ex& a) { return Ex(b) + a; }
inline Ex operator-(const Ex& a, double b) { return a - Ex(b); }
inline Ex operator-(double b, const Ex& a) { return Ex(b) - a; }
inline Ex operator*(const Ex& a, double b) { return a * Ex(b); }
inline Ex operator*(double b, const Ex& a) { return Ex(b) * a; }
inline Ex operator/(const Ex& a, double b) { return a / Ex(b); }
inline Ex fn(const char* f, const Ex& a) { return Ex(std::string(f) + "(" + a.s + ")"); }
inline Ex softplus(const Ex& a) { return fn("sp", a); }   // .func sp, in the deck's header
inline Ex atan(const Ex& a) { return fn("atan", a); }
inline Ex tanh(const Ex& a) { return fn("tanh", a); }
inline Ex sqrt(const Ex& a) { return fn("sqrt", a); }
inline Ex pow(const Ex& a, double e) { return Ex("pwr(" + a.s + "," + Ex(e).s + ")"); }
/// @brief What every deck that uses @ref Ex needs defined first.
inline const char* exHeader() { return ".func sp(x) {x > 30 ? x : ln(1 + exp(x))}\n"; }

/// @brief max(x, 0), rounded over about @p w volts.
template <class T> T pos(const T& x, double w) { return w * softplus(x / w); }
/// @brief max(x, 0) (where the corner does not matter: the slope there is continuous in what uses it).
template <int N> Dual<N> hard(const Dual<N>& x) { return x.v > 0.0 ? x : Dual<N>(0.0); }
inline double hard(double x) { return x > 0.0 ? x : 0.0; }
inline Ex hard(const Ex& x) { return Ex("max(" + x.s + ",0)"); }
/// @brief max(x, 0) with its corner rounded by a parabola over [0, r] (slope continuous).
constexpr double ramp = 0.5, gridRamp = 0.05;
template <int N> Dual<N> soft(const Dual<N>& x, double ramp_ = ramp)
{
    if (x.v >= ramp_) return x - 0.5 * ramp_;
    if (x.v <= 0.0) return Dual<N>(0.0);
    return x.chain(x.v * x.v / (2.0 * ramp_), x.v / ramp_);
}
inline double soft(double x, double ramp_ = ramp) { return x >= ramp_ ? x - 0.5 * ramp_ : x <= 0.0 ? 0.0 : x * x / (2.0 * ramp_); }
inline void softOf(double x, double& y, double& dy, double ramp_ = ramp)
{
    if (x >= ramp_) y = x - 0.5 * ramp_, dy = 1.0;
    else if (x <= 0.0) y = dy = 0.0;
    else y = x * x / (2.0 * ramp_), dy = x / ramp_;
}
inline Ex soft(const Ex& x, double ramp_ = ramp)
{
    const std::string r = Ex(ramp_).s;
    return Ex("(" + x.s + ">=" + r + " ? " + x.s + "-0.5*" + r + " : (" + x.s + ">0 ? " + x.s + "*" + x.s + "/(2*" + r + ") : 0))");
}
/// @brief min(x, 0), rounded the same way: a control grid's push on the cathode's current, which
///        stops at the cathode's potential (past it the grid takes the current itself).
template <class T> T below(const T& x) { return -soft(-x, gridRamp); }
inline void belowOf(double x, double& y, double& dy)
{
    softOf(-x, y, dy, gridRamp);
    y = -y;
}
template <class T> T knee(const T& vp, double kvb) { return atan(soft(vp) / kvb) * (2.0 / pi); }
template <class T> T gridCurrent(const T& vgk, double gc) { return gc * pow(hard(vgk), 1.5); }

/// @brief A function of one variable tabulated with its slope, read back by cubic Hermite
///        interpolation (value and slope continuous). Below the range: the first value, flat (the
///        tubes' functions are cut off there); above it: the last slope, straight on.
struct Table {
    double x0 = 0.0, x1 = 1.0, h = 1.0, inv = 1.0;
    std::vector<double> f, d;
    template <class Fn> void build(Fn fn, double a, double b, int n)   // fn: Dual<1> -> Dual<1>
    {
        x0 = a, x1 = b, h = (b - a) / (n - 1), inv = 1.0 / h;
        f.resize(static_cast<std::size_t>(n)), d.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const Dual<1> y = fn(Dual<1>::var(a + h * i, 0));
            f[static_cast<std::size_t>(i)] = y.v, d[static_cast<std::size_t>(i)] = y.d[0];
        }
    }
    void at(double x, double& y, double& dy) const
    {
        if (x <= x0) { y = f.front(), dy = 0.0; return; }
        if (x >= x1) { dy = d.back(), y = f.back() + dy * (x - x1); return; }
        const double u = (x - x0) * inv;
        const auto i = static_cast<std::size_t>(u);
        const double t = u - static_cast<double>(i), t2 = t * t, t3 = t2 * t;
        const double y0 = f[i], y1 = f[i + 1], m0 = d[i] * h, m1 = d[i + 1] * h;
        y = (2 * t3 - 3 * t2 + 1) * y0 + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * y1 + (t3 - t2) * m1;
        dy = ((6 * t2 - 6 * t) * y0 + (3 * t2 - 4 * t + 1) * m0 + (-6 * t2 + 6 * t) * y1 + (3 * t2 - 2 * t) * m1) * inv;
    }
};
constexpr int tableSize = 2048;   ///< 32 KB a tube: the three or four of a board stay in L2

/// @brief x^e for x > 0, fast.
inline double powPos(double x, double e)
{
    if (e == 2.0) return x * x;
    if (e == 1.5) return x * std::sqrt(x);
    if (e == 2.5) return x * x * std::sqrt(x);
    return fast::exp(e * fast::log(x));
}
/// @brief The plate's knee and its slope.
inline void kneeOf(double vp, double kvb, double& k, double& dk)
{
    double s, ds;
    softOf(vp, s, ds);
    const double q = s / kvb;
    k = fast::atan(q) * (2.0 / pi);
    dk = ds * (2.0 / pi) / (kvb * (1.0 + q * q));
}
inline void gridOf(double vg, double gc, double& i, double& di)
{
    if (vg <= 0.0) { i = di = 0.0; return; }
    const double r = std::sqrt(vg);
    i = gc * vg * r, di = 1.5 * gc * r;
}

// ---------------------------------------------------------------------------------------------
// The tubes. Pin order is each struct's; the currents are into the tube from each pin's node
// (the cathode's is minus their sum).

struct Pentode {
    static constexpr int pins = 4;   // k, g1, g2, p
    double mu, ex, kg, kp, kvb, screen, gc;   ///< screen: the screen's share of the cathode's current past the knee
    template <class T> void currents(const T* v, T* i) const   // v: g1, g2, p against k; i: g1, g2, p
    {
        const T s2 = soft(v[1]) + 1e-3;
        const T e = s2 / kp * softplus(kp * (1.0 / mu + below(v[0]) / s2));
        const T ik = pow(e, ex) / kg;
        const T ip = ik * (1.0 - screen) * knee(v[2], kvb);
        i[0] = gridCurrent(v[0], gc);
        i[1] = ik - ip;
        i[2] = ip;
    }
    /// @brief F(r) = (softplus(kp (1/mu + r)) / kp)^ex / kg: the cathode's current is Vg2^ex F(Vg1 / Vg2).
    void tabulate(Table& t) const
    {
        t.build([this](Dual<1> r) { return pow(softplus(kp * (1.0 / mu + r)) / kp, ex) / kg; }, -1.0 / mu - 30.0 / kp, 0.01, tableSize);
    }
    /// @brief The same currents from the table, with their slopes d[j * 3 + m] (row-major, by pin).
    void fast(const double* v, const Table& t, double* i, double* d) const
    {
        double s2, ds2;
        softOf(v[1], s2, ds2);
        s2 += 1e-3;
        double g, dg;
        belowOf(v[0], g, dg);
        const double r = g / s2;
        double F, dF, kn, dkn, ig, dig;
        t.at(r, F, dF);
        const double P = powPos(s2, ex);
        const double ik = P * F, dik1 = P * dF * dg / s2, dik2 = ds2 * (ex * P / s2 * F - P * dF * r / s2);
        kneeOf(v[2], kvb, kn, dkn);
        const double share = 1.0 - screen, ip = ik * share * kn;
        gridOf(v[0], gc, ig, dig);
        i[0] = ig, i[1] = ik - ip, i[2] = ip;
        d[0] = dig, d[1] = 0.0, d[2] = 0.0;
        d[6] = dik1 * share * kn, d[7] = dik2 * share * kn, d[8] = ik * share * dkn;
        d[3] = dik1 - d[6], d[4] = dik2 - d[7], d[5] = -d[8];
    }
};

struct Triode {
    static constexpr int pins = 3;   // k, g, p
    double mu, ex, kg, kp, kvb, gc;
    template <class T> void currents(const T* v, T* i) const   // v: g, p
    {
        const T vp = soft(v[1]) + 1e-3;
        const T e = vp / kp * softplus(kp * (1.0 / mu + v[0] / sqrt(kvb + vp * vp)));
        i[0] = gridCurrent(v[0], gc);
        i[1] = pow(e, ex) / kg;
    }
    /// @brief F(r) = (softplus(kp (1/mu + r)) / kp)^ex / kg: Ip = Vp^ex F(Vg / sqrt(kvb + Vp^2)).
    void tabulate(Table& t) const
    {
        t.build([this](Dual<1> r) { return pow(softplus(kp * (1.0 / mu + r)) / kp, ex) / kg; }, -1.0 / mu - 30.0 / kp, 0.6, tableSize);
    }
    void fast(const double* v, const Table& t, double* i, double* d) const
    {
        double vp, dvp;
        softOf(v[1], vp, dvp);
        vp += 1e-3;
        const double q = std::sqrt(kvb + vp * vp), r = v[0] / q;
        double F, dF, ig, dig;
        t.at(r, F, dF);
        const double P = powPos(vp, ex);
        const double drp = -v[0] * vp / (q * q * q);
        gridOf(v[0], gc, ig, dig);
        i[0] = ig, i[1] = P * F;
        d[0] = dig, d[1] = 0.0;
        d[2] = P * dF / q;
        d[3] = dvp * (ex * P / vp * F + P * dF * drp);
    }
};

struct GatedBeam {
    static constexpr int pins = 4;   // k, g1 (limiter), accelerator with g3, p
    double mu, xs, w, ka, plate, kvb, gc;   ///< plate: the plate's share of the beam past the knee
    template <class T> void currents(const T* v, T* i) const   // v: g1, acc, p
    {
        const T va = soft(v[1]);
        const T gate = tanh(pow(pos(v[0] + va / mu, w) / xs, 1.5));
        const T ib = ka * pow(va, 1.5) * gate;
        const T ip = ib * plate * knee(v[2], kvb);
        i[0] = gridCurrent(v[0], gc);
        i[1] = ib - ip;
        i[2] = ip;
    }
    /// @brief G(x) = tanh((w softplus(x / w) / xs)^1.5): the gate, x = Vg1 + Vacc / mu.
    void tabulate(Table& t) const
    {
        t.build([this](Dual<1> x) { return tanh(pow(pos(x, w) / xs, 1.5)); }, -30.0 * w, 6.0 * xs, tableSize);
    }
    void fast(const double* v, const Table& t, double* i, double* d) const
    {
        double va, dva;
        softOf(v[1], va, dva);
        const double x = v[0] + va / mu;
        double G, dG, kn, dkn, ig, dig;
        t.at(x, G, dG);
        const double rt = std::sqrt(va), A = va * rt, dA = 1.5 * rt;
        const double ib = ka * A * G, db1 = ka * A * dG, db2 = dva * ka * (dA * G + A * dG / mu);
        kneeOf(v[2], kvb, kn, dkn);
        const double ip = ib * plate * kn;
        gridOf(v[0], gc, ig, dig);
        i[0] = ig, i[1] = ib - ip, i[2] = ip;
        d[0] = dig, d[1] = 0.0, d[2] = 0.0;
        d[6] = db1 * plate * kn, d[7] = db2 * plate * kn, d[8] = ib * plate * dkn;
        d[3] = db1 - d[6], d[4] = db2 - d[7], d[5] = -d[8];
    }
};

struct SheetBeam {
    static constexpr int pins = 7;   // k, g1, accelerator, deflector 1, deflector 2, plate 1, plate 2
    double mu, ex, kg, kp, acc, swing, kvb, gc;   ///< acc: the accelerator's share; swing: the deflectors' tanh scale
    template <class T> void currents(const T* v, T* i) const   // v: g1, acc, d1, d2, p1, p2
    {
        const T sa = soft(v[1]) + 1e-3;
        const T e = sa / kp * softplus(kp * (1.0 / mu + v[0] / sa));   // a positive grid pushes on (its accelerator is never near 0)
        const T ib = pow(e, ex) / kg;
        const T toPlates = ib * (1.0 - acc);
        const T split = 0.5 + 0.5 * tanh((v[2] - v[3]) / swing);   // the beam leans to the more positive deflector's plate
        const T ip1 = toPlates * split * knee(v[4], kvb);
        const T ip2 = toPlates * (1.0 - split) * knee(v[5], kvb);
        i[0] = gridCurrent(v[0], gc);
        i[1] = ib - ip1 - ip2;
        i[2] = T(0.0);   // the deflectors take nothing
        i[3] = T(0.0);
        i[4] = ip1;
        i[5] = ip2;
    }
    void tabulate(Table& t) const
    {
        t.build([this](Dual<1> r) { return pow(softplus(kp * (1.0 / mu + r)) / kp, ex) / kg; }, -1.0 / mu - 30.0 / kp, 0.6, tableSize);
    }
    void fast(const double* v, const Table& t, double* i, double* d) const   // d: 6 x 6
    {
        double sa, dsa;
        softOf(v[1], sa, dsa);
        sa += 1e-3;
        const double r = v[0] / sa;
        double F, dF, k1, dk1, k2, dk2, ig, dig;
        t.at(r, F, dF);
        const double P = powPos(sa, ex);
        const double ib = P * F, db1 = P * dF / sa, db2 = dsa * (ex * P / sa * F - P * dF * r / sa);
        const double th = fast::tanh((v[2] - v[3]) / swing), split = 0.5 + 0.5 * th, ds = 0.5 * (1.0 - th * th) / swing;
        kneeOf(v[4], kvb, k1, dk1);
        kneeOf(v[5], kvb, k2, dk2);
        const double tp = 1.0 - acc;
        const double ip1 = ib * tp * split * k1, ip2 = ib * tp * (1.0 - split) * k2;
        gridOf(v[0], gc, ig, dig);
        for (int k = 0; k < 36; ++k) d[k] = 0.0;
        i[0] = ig, i[1] = ib - ip1 - ip2, i[2] = 0.0, i[3] = 0.0, i[4] = ip1, i[5] = ip2;
        d[0] = dig;
        double* p1 = d + 24;   // plate 1's row
        p1[0] = db1 * tp * split * k1, p1[1] = db2 * tp * split * k1, p1[2] = ib * tp * ds * k1, p1[3] = -p1[2], p1[4] = ib * tp * split * dk1;
        double* p2 = d + 30;
        p2[0] = db1 * tp * (1.0 - split) * k2, p2[1] = db2 * tp * (1.0 - split) * k2, p2[2] = -ib * tp * ds * k2, p2[3] = -p2[2], p2[5] = ib * tp * (1.0 - split) * dk2;
        double* a = d + 6;   // the accelerator's: the beam less the plates'
        a[0] = db1 - p1[0] - p2[0], a[1] = db2 - p1[1] - p2[1];
        for (int m = 2; m < 6; ++m) a[m] = -p1[m] - p2[m];
    }
};

// ---------------------------------------------------------------------------------------------
// The types (fitted by tools/metasonix/fit.cpp to the data sheets' points)

namespace tube {
inline constexpr Pentode t6AU6{42.92, 1.149, 182.4, 228.4, 12.0, 0.29, 2e-3};     ///< and the 12AU6
inline constexpr Pentode t6AK5{48.48, 1.1, 103.92, 118.4, 10.0, 0.25, 2e-3};
inline constexpr Pentode t6CY5{46.33, 1.1, 83.779, 102.6, 8.0, 0.13, 2e-3};
inline constexpr Pentode t13Z10p{13.17, 2.0, 2854.8, 175.4, 15.0, 0.08, 6e-3};   ///< the 13Z10's beam power section
inline constexpr Triode t6BQ7{38.0, 2.0, 586.19, 103.0, 300.0, 2e-3};
inline constexpr GatedBeam t6BN6{24.47, 2.25, 0.3642, 1.265e-5, 0.6, 3.0, 1e-3};  ///< and the 4BN6
inline constexpr GatedBeam t13Z10g{20.46, 5.059, 0.3785, 1.276e-5, 0.6, 8.0, 1e-3};
inline constexpr SheetBeam t6AR8{28.39, 2.5, 7707.5, 92.17, 0.04, 20.0, 20.0, 2e-3};
}  // namespace tube

}  // namespace ms
