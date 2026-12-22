// VaFilter.cpp: Fredemus' va-filter (GPL-3.0) in C++ - see VaFilter.hpp. Each function is the Rust
// one of the same name (filter/sallen_key.rs, filter/svf.rs, filter/solver.rs, resampling.rs) with its
// numbers unchanged; the one change is a cap on the homotopy's rounds, so that a sample can never take
// unbounded time on the audio thread.
#include <algorithm>
#include <cmath>

#include "VaFilter.hpp"

namespace va {

namespace {

constexpr double tol = 1e-5;
constexpr int homotopyRounds = 64;   ///< not in va-filter: its loop has no bound

/// @brief solver.rs eval_opamp: the op amp's output as tanh of its input.
void opamp(double vIn, double vOut, double& residue, double& jacobian)
{
    const double t = tanhLevien(vIn);
    residue = t - vOut;
    jacobian = 1.0 - t * t;
    if (jacobian == 0.0) jacobian = (vIn < 0.0 ? -1.0 : 1.0) * 1e-9;
}

/// @brief solver.rs eval_diodepair: two Shockley diodes, anti-parallel.
void diodePair(double vIn, double iOut, double is, double eta, double& residue, double& jacobian)
{
    constexpr double vt = 25e-3, lim = 1e34;
    const double vtInv = 1.0 / (vt * eta);
    const double x = vIn * vtInv;
    const double e1 = std::exp(x), e2 = std::exp(-x);
    residue = std::clamp(is * (e1 - e2), -lim, lim) - iOut;
    jacobian = std::clamp(is * (e1 + e2), -lim, lim) * vtInv;
}

bool finite(const double* v, int n)
{
    for (int i = 0; i < n; ++i)
        if (!std::isfinite(v[i])) return false;
    return true;
}

}  // namespace

double tanhLevien(double x)
{
    const double x2 = x * x, x3 = x2 * x, x5 = x3 * x2;
    const double a = x + 0.16489087 * x3 + 0.00985468 * x5;
    return a / std::sqrt(1.0 + a * a);
}

// ---------------------------------------------------------------- Sallen-Key (SallenKeyCoreFast)

void SallenKey::update()
{
    const float g = params->g;
    const float res = std::clamp(params->res * 0.79f, 0.01f, 0.99f);   // the model oscillates from 0.8
    const double gd = g, rd = res;
    fq30 = -0.25 / rd;
    fq22 = 2.0 * gd;
    fq20 = (0.25 + 0.5 * gd) / rd;
    fq42 = 2.0 * gd + 1.0;
    fq52 = -(2.0 * gd + 1.0);
    b0 = 4.0f * g;
    c02 = -4.0f * g;
    c10 = g / res;
    c12 = 4.0f * g;
    eq1 = 2.0f * g;
    fy00 = -0.25f / res;
}

void SallenKey::reset()
{
    s[0] = s[1] = 0.0f;
    std::fill(std::begin(solver.pFull), std::end(solver.pFull), 0.0);
    const double zero[3] = {}, p0[2] = {};
    std::copy(zero, zero + 3, solver.z);
    evaluate(zero);
    solver.setOrigin(p0, zero);
}

float SallenKey::tick(float input)
{
    input *= params->drive;
    const double p[2] = {s[1], s[0] + eq1 * input};
    homotopy(p);
    const float vout = fy00 * static_cast<float>(solver.z[0]);
    s[0] = s[0] + b0 * input + static_cast<float>(solver.z[2]) * c02;
    s[1] = s[1] + static_cast<float>(solver.z[0]) * c10 + static_cast<float>(solver.z[2]) * c12;
    if (!std::isfinite(s[0]) || !std::isfinite(s[1]) || !std::isfinite(vout)) {
        reset();
        return 0.0f;
    }
    return vout;
}

void SallenKey::homotopy(const double* p)
{
    contributions(p);
    if (solver.resMaxAbs < tol) return;
    double a = 0.5, best = 0.0;
    for (int round = 0; best < 1.0 && round < homotopyRounds; ++round) {
        double pa[2];
        for (int i = 0; i < 2; ++i) pa[i] = solver.lastP[i] * (1.0 - a) + a * p[i];
        contributions(pa);
        if (solver.resMaxAbs < tol) {
            best = a;
            a = 1.0;
        } else {
            const double next = 0.5 * (a + best);
            if (!(best < next && next < a)) break;
            a = next;
        }
    }
}

void SallenKey::contributions(const double* p)
{
    solver.pFull[2] = p[0];
    solver.pFull[4] = -p[1];
    solver.pFull[5] = p[1];
    const double np[2] = {p[0] - solver.lastP[0], p[1] - solver.lastP[1]};
    const double b[3] = {0.0, jq[2] * np[0], (-jq[4] - 1.0) * np[1]};
    double x[3];
    solveLinear(b, x);
    for (int i = 0; i < 3; ++i) solver.z[i] = solver.lastZ[i] - x[i];
    for (int iteration = 0; iteration < 500; ++iteration) {
        evaluate(solver.z);
        solver.resMaxAbs = 0.0;
        for (double r : solver.residue) {
            if (!std::isfinite(r)) {
                solver.resMaxAbs = 1000.0;
                return;
            }
            solver.resMaxAbs = std::max(solver.resMaxAbs, std::fabs(r));
        }
        if (solver.resMaxAbs < tol) break;
        solveLinear(solver.residue, x);
        for (int i = 0; i < 3; ++i) solver.z[i] -= x[i];
    }
    if (solver.resMaxAbs < tol && finite(solver.z, 3)) solver.setOrigin(p, solver.z);
}

void SallenKey::solveLinear(const double* b, double* x) const
{
    const double j01 = jq[0];
    const double j10 = jq[2] * fq20 - fq30;
    const double j12 = jq[2] * fq22;
    const double j20 = jq[4] * fq40 - fq50;
    const double j21 = jq[4] + 1.0;
    const double j22 = jq[4] * fq42 - fq52;
    const double den = j01 * j10 * j22 - j01 * j12 * j20 + j10 * j21;
    x[0] = (b[0] * j12 * j21 + b[1] * j01 * j22 - b[2] * j01 * j12 + b[1] * j21) / den;
    x[2] = (-j10 * x[0] + b[1]) / j12;
    x[1] = (b[0] + x[2]) / j01;
}

void SallenKey::evaluate(const double* z)
{
    const double q[6] = {z[1],
                         z[2],
                         solver.pFull[2] + z[0] * fq20 + z[2] * fq22,
                         z[0] * fq30,
                         solver.pFull[4] + z[0] * 0.25 + z[1] + z[2] * fq42,
                         solver.pFull[5] + z[0] * -1.25 - z[1] + z[2] * fq52};
    double j1, j2, j3;
    opamp(q[0], q[1], solver.residue[0], j1);
    opamp(q[2], q[3], solver.residue[1], j2);
    diodePair(q[4], q[5], 1e-15, 1.7, solver.residue[2], j3);
    jq[0] = j1, jq[2] = j2, jq[4] = j3;
}

// ---------------------------------------------------------------- SVF (SvfCoreFast)

void Svf::update()
{
    const double g = static_cast<double>(params->g * 2.0f);
    c1 = 2.0 * g;
    c2 = params->zeta;
}

void Svf::reset()
{
    s[0] = s[1] = 0.0f;
    std::fill(std::begin(solver.pFull), std::end(solver.pFull), 0.0);
    const double zero[4] = {}, p0[3] = {};
    std::copy(zero, zero + 4, solver.z);
    evaluate(zero);
    solver.setOrigin(p0, zero);
}

float Svf::tick(float input)
{
    input = -input * params->drive;   // the svf inverts it
    const double p[3] = {-s[0], -s[1], input};
    homotopy(p);
    vout[0] = static_cast<float>(solver.z[3]);
    vout[1] = static_cast<float>(solver.z[2]);
    vout[2] = static_cast<float>(solver.z[1]);
    s[0] = s[0] - 2.0f * static_cast<float>(c1 * solver.z[1]);
    s[1] = s[1] - 2.0f * static_cast<float>(c1 * solver.z[2]);
    if (!std::isfinite(s[0]) || !std::isfinite(s[1])) {
        reset();
        return 0.0f;
    }
    return output(input, params->zeta);
}

float Svf::output(float input, float k) const
{
    switch (params->mode) {
    case 0: return vout[0];               // low pass
    case 1: return vout[2];               // high pass
    case 2: return vout[1];               // band pass
    case 3: return input + k * vout[1];   // notch
    default: return k * vout[1];          // band pass, its peak normalised
    }
}

void Svf::homotopy(const double* p)
{
    contributions(p);
    if (solver.resMaxAbs < tol) return;
    double a = 0.5, best = 0.0;
    for (int round = 0; best < 1.0 && round < homotopyRounds; ++round) {
        double pa[3];
        for (int i = 0; i < 3; ++i) pa[i] = solver.lastP[i] * (1.0 - a) + a * p[i];
        contributions(pa);
        if (solver.resMaxAbs < tol) {
            best = a;
            a = 1.0;
        } else {
            const double next = 0.5 * (a + best);
            if (!(best < next && next < a)) break;
            a = next;
        }
    }
}

void Svf::contributions(const double* p)
{
    solver.pFull[2] = p[0];
    solver.pFull[4] = p[1];
    solver.pFull[7] = p[2];
    const double np[3] = {p[0] - solver.lastP[0], p[1] - solver.lastP[1], p[2] - solver.lastP[2]};
    const double b[4] = {0.0, jq[2] * np[0], jq[4] * np[1], -np[2]};
    double x[4];
    solveLinear(b, x);
    for (int i = 0; i < 4; ++i) solver.z[i] = solver.lastZ[i] - x[i];
    for (int iteration = 0; iteration < 100; ++iteration) {
        evaluate(solver.z);
        solver.resMaxAbs = 0.0;
        for (double r : solver.residue) {
            if (!std::isfinite(r)) {
                solver.resMaxAbs = 1000.0;
                return;
            }
            solver.resMaxAbs = std::max(solver.resMaxAbs, std::fabs(r));
        }
        if (solver.resMaxAbs < tol) break;
        solveLinear(solver.residue, x);
        for (int i = 0; i < 4; ++i) solver.z[i] -= x[i];
    }
    if (solver.resMaxAbs < tol && finite(solver.z, 4)) solver.setOrigin(p, solver.z);
}

void Svf::evaluate(const double* z)
{
    double q[8];
    std::copy(std::begin(solver.pFull), std::end(solver.pFull), q);
    q[0] += z[0];
    q[1] += z[1];
    q[2] += c1 * z[1] - z[2];
    q[3] += z[2];
    q[4] += c1 * z[2] - z[3];
    q[5] += z[3];
    q[6] += -z[0] - z[2];
    q[7] += 4.0 * z[0] + z[1] + c2 * z[2] + 2.0 * z[3];
    double j1, j2, j3, j4;
    opamp(q[0], q[1], solver.residue[0], j1);
    opamp(q[2], q[3], solver.residue[1], j2);
    opamp(q[4], q[5], solver.residue[2], j3);
    diodePair(q[6], q[7], 1e-12, 1.28, solver.residue[3], j4);
    jq[0] = j1, jq[2] = j2, jq[4] = j3, jq[6] = j4;
}

void Svf::solveLinear(const double* b, double* x) const
{
    const double j00 = jq[0];
    const double j11 = jq[2] * c1;
    const double j12 = -jq[2] - 1.0;
    const double j22 = jq[4] * c1;
    const double j23 = -jq[4] - 1.0;
    const double j30 = -jq[6] - 4.0;
    const double j32 = -jq[6] - c2;
    x[0] = (((-b[0] + b[3]) * j12 - j32 * (b[0] * j11 + b[1])) * j23 + 2.0 * b[2] * j12 - 2.0 * j22 * (b[0] * j11 + b[1])) /
           (((j30 - j00) * j12 - j32 * j00 * j11) * j23 - 2.0 * j00 * j11 * j22);
    x[1] = j00 * x[0] - b[0];
    x[2] = (-j11 * x[1] + b[1]) / j12;
    x[3] = 0.5 * (j30 * x[0] + j32 * x[2] - b[3] - x[1]);
}

// ---------------------------------------------------------------- the half-band filter

float Halfband::Allpass::process(float input)
{
    x2 = x1, x1 = x0, x0 = input;
    y2 = y1, y1 = y0;
    const float out = x2 + (input - y2) * a;
    y0 = out;
    return out;
}

Halfband::Halfband()
{
    constexpr float ca[4] = {0.07711507983241622f, 0.4820706250610472f, 0.7968204713315797f, 0.9412514277740471f};
    constexpr float cb[4] = {0.2659685265210946f, 0.6651041532634957f, 0.8841015085506159f, 0.9820054141886075f};
    for (int i = 0; i < 4; ++i) a[i].a = ca[i], b[i].a = cb[i];
}

float Halfband::process(float input)
{
    float x = input, y = input;
    for (Allpass& f : a) x = f.process(x);
    for (Allpass& f : b) y = f.process(y);
    const float out = (x + oldOut) * 0.5f;
    oldOut = y;
    return out;
}

void Halfband::reset()
{
    for (Allpass& f : a) f = Allpass{f.a};
    for (Allpass& f : b) f = Allpass{f.a};
    oldOut = 0.0f;
}

}  // namespace va
