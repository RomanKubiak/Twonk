#include "VacMod.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <mutex>
#include <vector>

/// @file VacMod.cpp
/// @brief The vacmod board, stage by stage. Part numbers are the schematic's (gen_vacmod.py).

namespace vacmod {

namespace {

constexpr float pi = 3.14159265358979f;
constexpr float vt = 0.02585f;          ///< thermal voltage at 300 K

// the board
constexpr float hvRaw = 150.0f;         ///< M1, the external B+
constexpr float r5 = 1e3f, c10 = 22e-6f, r6 = 22e3f, c11 = 10e-6f;
constexpr float neonAmps = (150.0f - 90.0f) / 220e3f;   ///< R7 into the lit NE-2
constexpr float r9 = 220e3f, r10 = 68e3f;               ///< MOD_SUM to ground; V1A's grid stopper
constexpr float r11 = 68e3f, r12 = 1e3f, c13 = 22e-6f;  ///< V1A's plate load, cathode, bypass
constexpr float r14 = 47e3f, r15 = 1e3f, r16 = 47e3f;   ///< V1B: plate, cathode to tap, tap to ground
constexpr float rPlate2 = 47e3f;                        ///< R26 / R27
constexpr float rv2 = 500.0f;                           ///< the cathode balance trim
constexpr float r21 = 470.0f;                           ///< Q1's emitter
constexpr float vBias = 24.0f * 11e3f / (220e3f + 11e3f);   ///< R22 / R23 at Q1's base
constexpr float rBias = 220e3f * 11e3f / (220e3f + 11e3f);
constexpr float carrierGain = rBias / (10e3f + rBias);      ///< the carrier through R20 into that divider
constexpr float beta = 100.0f, isQ1 = 1e-14f;               ///< MPSA42 near 1 mA
constexpr float diffGain = 47e3f / 220e3f;                  ///< U3A: R30 / R29
constexpr float cmLeak = 0.002f;                            ///< 1 % resistors: what of the common mode gets through
constexpr float rail = 6.0f;                                ///< the TL072's swing about VMID on 15 V
constexpr float fbGain = 220e3f / 100e3f;                   ///< U3B: R37 / R36
constexpr float r39 = 10e3f, rv4 = 1e6f, r40 = 470e3f;
constexpr float gridK = 4e-4f;                              ///< grid current, A / V^1.5
constexpr float sourceOhms = 1e3f;                          ///< a line output into the MOD jack

/// @brief 2^p to about 1e-4 relative, without libm (the solves call it some thirty times a sample).
inline float fastExp2(float p)
{
    p = std::clamp(p, -126.0f, 126.0f);
    int i = static_cast<int>(p);   // floor, without the libm call
    if (static_cast<float>(i) > p) --i;
    const float whole = static_cast<float>(i), z = p - whole;
    const float poly = 1.0f + z * (0.69314718f + z * (0.24022651f + z * (0.05550411f + z * (0.00961813f + z * 0.00133336f))));
    const std::uint32_t bits = static_cast<std::uint32_t>(static_cast<int>(whole) + 127) << 23;
    float scale;
    std::memcpy(&scale, &bits, sizeof scale);
    return poly * scale;
}

/// @brief log2 to about 1e-4 absolute: a minimax cubic on the mantissa.
inline float fastLog2(float x)
{
    std::uint32_t bits;
    x = std::max(x, 1e-30f);
    std::memcpy(&bits, &x, sizeof bits);
    const float exponent = static_cast<float>(static_cast<int>((bits >> 23) & 255u) - 127);
    bits = (bits & 0x007FFFFFu) | 0x3F800000u;
    float m;
    std::memcpy(&m, &bits, sizeof m);   // 1 .. 2
    const float t = m - 1.0f;
    return exponent + t * (1.4425449f + t * (-0.7181452f + t * (0.4575485f + t * (-0.2779042f + t * (0.1217970f + t * -0.0258411f)))));
}

inline float fastExp(float x) { return fastExp2(x * 1.44269504f); }
inline float fastLog(float x) { return fastLog2(x) * 0.69314718f; }

/// @brief A log pot's travel as a fraction, near enough an audio taper.
inline float taper(float x) { return x * x; }

/// @brief The op amp's output near its rails.
inline float railClip(float x)
{
    const float a = std::fabs(x);
    if (a < rail * 0.7f) return x;
    return std::copysign(rail * 0.7f + rail * 0.3f * std::tanh((a - rail * 0.7f) / (rail * 0.3f)), x);
}

/// @brief The second V2 triode, 3 % hotter than the first: two of a type never match. The same
///        curve as the first, scaled.
constexpr float matchB = 1.03f;

/// @brief A tube's plate current over a grid of Vgk and Vpk, looked up bilinearly; the slopes
///        are the interpolant's own, so Newton sees one smooth-enough surface.
struct Table {
    float gLow = 0.0f, invGStep = 0.0f, pHigh = 0.0f, invPStep = 0.0f;
    int ng = 0, np = 0;
    std::vector<float> ip;   ///< [vgk][vpk]

    void build(const Triode& t, float gl, float gh, float gStep, float ph, float pStep)
    {
        gLow = gl, invGStep = 1.0f / gStep, pHigh = ph, invPStep = 1.0f / pStep;
        ng = static_cast<int>((gh - gl) / gStep) + 2, np = static_cast<int>(ph / pStep) + 2;
        ip.assign(static_cast<std::size_t>(ng * np), 0.0f);
        for (int i = 0; i < ng; ++i)
            for (int j = 0; j < np; ++j) {
                float g, p;
                koren(t, gl + static_cast<float>(i) * gStep, static_cast<float>(j) * pStep, ip[static_cast<std::size_t>(i * np + j)], g, p);
            }
    }
    void lookup(float scale, float vgk, float vpk, float& out, float& g, float& p) const
    {
        constexpr float leak = 1e-9f;
        float fx = (vgk - gLow) * invGStep, fy = vpk * invPStep;
        fx = std::clamp(fx, 0.0f, static_cast<float>(ng - 2) + 0.999f);
        if (fy <= 0.0f) {
            out = 0.0f, g = leak, p = leak;
            return;
        }
        fy = std::min(fy, static_cast<float>(np - 2) + 0.999f);
        const int i = static_cast<int>(fx), j = static_cast<int>(fy);
        const float tx = fx - static_cast<float>(i), ty = fy - static_cast<float>(j);
        const float* row0 = &ip[static_cast<std::size_t>(i * np + j)];
        const float* row1 = row0 + np;
        const float v00 = row0[0], v01 = row0[1], v10 = row1[0], v11 = row1[1];
        const float a = v00 + (v01 - v00) * ty, b = v10 + (v11 - v10) * ty;
        out = scale * (a + (b - a) * tx);
        g = scale * (b - a) * invGStep + leak;
        p = scale * ((v01 - v00) + ((v11 - v10) - (v01 - v00)) * tx) * invPStep + leak;
    }
};

Table table2P, table1P;            ///< 6N2P, 6N1P
std::vector<float> tailTable;      ///< Q1's collector current against its base drive
constexpr float tailLow = -2.0f, tailHigh = 4.0f, tailStep = 0.0005f;
std::once_flag tablesBuilt;

inline void tube2P(float vgk, float vpk, float& ip, float& g, float& p) { table2P.lookup(1.0f, vgk, vpk, ip, g, p); }
inline void tube1PA(float vgk, float vpk, float& ip, float& g, float& p) { table1P.lookup(1.0f, vgk, vpk, ip, g, p); }
inline void tube1PB(float vgk, float vpk, float& ip, float& g, float& p) { table1P.lookup(matchB, vgk, vpk, ip, g, p); }

/// @brief V1A's plate for a grid-cathode voltage: Vp = B+ - R11 Ip(Vgk, Vp - Vk).
float solvePlate(float vgk, float vk, float bpa, float& vp, float& ip)
{
    vp = std::clamp(vp, vk, bpa);
    float g = 0.0f, p = 0.0f;
    for (int i = 0; i < 3; ++i) {
        tube2P(vgk, vp - vk, ip, g, p);
        const float f = vp - bpa + r11 * ip;
        const float step = f / (1.0f + r11 * p);
        vp = std::clamp(vp - step, vk, bpa);
        ip += p * step;   // the current where the step landed, to first order
        if (std::fabs(step) < 2e-3f) break;
    }
    ip = (bpa - vp) / r11;   // what the load line says, exactly
    return vp;
}

/// @brief The cathodyne's current for its grid at @p vg (to ground): I = Ip(vg - I (R15 + R16), B+ - I (R14 + R15 + R16)).
float solveCathodyne(float vg, float bpa, float i)
{
    float ip = 0.0f, g = 0.0f, p = 0.0f;
    const float rTotal = r14 + r15 + r16;
    i = std::clamp(i, 0.0f, bpa / rTotal);
    for (int n = 0; n < 3; ++n) {
        tube2P(vg - i * (r15 + r16), bpa - i * rTotal, ip, g, p);
        const float f = i - ip;
        const float step = f / (1.0f + g * (r15 + r16) + p * rTotal);
        i = std::clamp(i - step, 0.0f, bpa / rTotal);
        if (std::fabs(step) < 5e-8f) break;
    }
    return i;
}

/// @brief Q1's emitter current for its base drive (Thevenin @p vth): solved for ln(Ie).
float solveTailExact(float vth, float& logIe)
{
    const float req = r21 + rBias / (beta + 1.0f);
    static const float offset = std::log(beta / (beta + 1.0f)) - std::log(isQ1);
    for (int n = 0; n < 40; ++n) {
        const float ie = std::exp(logIe);
        const float f = vth - ie * req - vt * (logIe + offset);
        const float step = f / (-ie * req - vt);
        logIe = std::clamp(logIe - std::clamp(step, -2.0f, 2.0f), -40.0f, std::log(0.05f));
        if (std::fabs(step) < 1e-6f) break;
    }
    return std::exp(logIe) * beta / (beta + 1.0f);
}

/// @brief The same, from the table.
float solveTail(float vth, float&)
{
    const float f = std::clamp((vth - tailLow) / tailStep, 0.0f, static_cast<float>(tailTable.size() - 2) + 0.999f);
    const int i = static_cast<int>(f);
    const float t = f - static_cast<float>(i);
    return tailTable[static_cast<std::size_t>(i)] + (tailTable[static_cast<std::size_t>(i) + 1] - tailTable[static_cast<std::size_t>(i)]) * t;
}

/// @brief The long-tailed pair: the tail node @p t and V2A's current @p ia, for grid voltages
///        @p ga / @p gb, tail current @p it, the trim at @p balance and B+ @p bp.
void solvePair(float ga, float gb, float it, float balance, float bp, float& t, float& ia)
{
    it = std::max(it, 1e-7f);
    const float ra = rv2 * balance, rb = rv2 * (1.0f - balance);
    ia = std::clamp(ia, 0.0f, it);
    for (int n = 0; n < 3; ++n) {
        const float ib = it - ia;
        float ipA, gA, pA, ipB, gB, pB;
        const float kA = t + ia * ra, kB = t + ib * rb;
        tube1PA(ga - kA, bp - rPlate2 * ia - kA, ipA, gA, pA);
        tube1PB(gb - kB, bp - rPlate2 * ib - kB, ipB, gB, pB);
        const float f1 = ia - ipA, f2 = ib - ipB;
        // d/dt and d/dia of each, from the slopes of Ip in Vgk and Vpk
        const float a11 = gA + pA, a12 = 1.0f + gA * ra + pA * (rPlate2 + ra);
        const float a21 = gB + pB, a22 = -1.0f - (gB * rb + pB * (rPlate2 + rb));
        const float det = a11 * a22 - a12 * a21;
        if (std::fabs(det) < 1e-12f) break;
        const float dt = (f1 * a22 - a12 * f2) / det, dia = (a11 * f2 - a21 * f1) / det;
        t = std::clamp(t - std::clamp(dt, -5.0f, 5.0f), 0.0f, bp);
        ia = std::clamp(ia - dia, 0.0f, it);
        if (std::fabs(dt) < 5e-4f && std::fabs(dia) < 5e-8f) break;
    }
}

/// @brief The feedback clipper's node: (drive - v) / R39 = diodes(v) + v / RV4.
float solveClipper(float drive, int clip, float v)
{
    if (clip == Settings::clean) return drive * rv4 / (rv4 + r39);
    const float is = clip == Settings::silicon ? 2.52e-9f : 1.35e-10f;   // 1N4148; BAT41 (0.45 V at 1 mA)
    const float nvt = (clip == Settings::silicon ? 1.752f : 1.1f) * vt;
    if (std::fabs(drive) < (clip == Settings::silicon ? 0.25f : 0.15f)) return drive * rv4 / (rv4 + r39);   // under a microamp: no knee yet
    float lo = std::min(0.0f, drive), hi = std::max(0.0f, drive);
    v = std::clamp(v, lo, hi);
    for (int n = 0; n < 12; ++n) {
        const float x = std::clamp(v / nvt, -60.0f, 60.0f);
        const float e = fastExp(x), ie = 1.0f / e;
        const float f = (drive - v) / r39 - is * (e - ie) - v / rv4;
        const float df = -1.0f / r39 - is * (e + ie) / nvt - 1.0f / rv4;
        if (f > 0.0f) lo = v; else hi = v;   // f falls as v rises: keep the bracket
        float next = v - f / df;
        if (next <= lo || next >= hi) next = 0.5f * (lo + hi);
        if (std::fabs(next - v) < 1e-5f) return next;
        v = next;
    }
    return v;
}

}  // namespace

void prepareTables()
{
    std::call_once(tablesBuilt, [] {
        // what this board can reach: B+ under 160 V; past the low end the tube is cut off
        table2P.build(tube6N2P, -6.0f, 3.0f, 0.02f, 160.0f, 0.5f);
        table1P.build(tube6N1P, -12.0f, 4.0f, 0.02f, 160.0f, 0.5f);
        tailTable.resize(static_cast<std::size_t>((tailHigh - tailLow) / tailStep) + 2);
        float logIe = std::log(1e-12f);
        for (std::size_t i = 0; i < tailTable.size(); ++i) tailTable[i] = solveTailExact(tailLow + static_cast<float>(i) * tailStep, logIe);
    });
}

void koren(const Triode& t, float vgk, float vpk, float& ip, float& g, float& p)
{
    constexpr float leak = 1e-9f;   // a whisper of conductance, so Newton never meets a flat zero
    if (vpk <= 0.0f) {
        ip = 0.0f, g = leak, p = leak;
        return;
    }
    const float invMu = t.invMu, invKp = t.invKp, invKg1 = t.invKg1;
    const float invS = 1.0f / std::sqrt(t.kvb + vpk * vpk);
    const float a = t.kp * (invMu + vgk * invS);
    float soft, sig;
    if (a > 16.0f) {   // ln(1 + e^a) is a to within 1e-7
        soft = a, sig = 1.0f;
    } else if (a < -16.0f) {
        soft = fastExp(a), sig = soft;
    } else {
        const float e = fastExp(a), onePlus = 1.0f + e;
        soft = fastLog(onePlus), sig = e / onePlus;
    }
    const float e1 = vpk * invKp * soft;
    if (e1 <= 1e-9f) {
        ip = 0.0f, g = leak, p = leak;
        return;
    }
    const float pw = fastExp2((t.ex - 1.0f) * fastLog2(e1));
    ip = pw * e1 * invKg1;
    const float dIdE = t.ex * pw * invKg1;
    g = dIdE * vpk * sig * invS + leak;
    p = dIdE * (soft * invKp - vpk * vpk * vgk * sig * invS * invS * invS) + leak;
}

float driveVolts(float drive) { return 0.001f * std::pow(1000.0f, std::clamp(drive, 0.0f, 1.0f)); }   // 1 mV .. 1 V: the board clips past ~50 mV
float apcHz(float pitch) { return 1.44f / ((1e3f + 500e3f * (1.0f - std::clamp(pitch, 0.0f, 1.0f)) + 2.0f * 1e3f) * 10e-9f); }
float apcPulseSeconds(float pulse) { return 1.1f * (1e3f + 500e3f * std::clamp(pulse, 0.0f, 1.0f)) * 100e-9f; }

void Circuit::HighPass::set(float hz, float r) { a = 1.0f - std::exp(-2.0f * pi * hz / r); }

void Circuit::solveDc(float balance)
{
    // no signal, the capacitors open: iterate the stages and the supply until they agree
    float bp = hvRaw, bpa = hvRaw, vk = 1.0f, vp = 80.0f, i1b = 1e-3f, t = 2.0f, ia = 5e-4f, logIe = std::log(1e-3f);
    float i1a = 0.0f, it = 0.0f;
    for (int n = 0; n < 300; ++n) {
        solvePlate(0.0f - vk, vk, bpa, vp, i1a);
        vk += 0.5f * (i1a * r12 - vk);
        i1b = solveCathodyne(i1b * r16, bpa, i1b);   // the grid on the tap, through R13
        it = solveTail(vBias, logIe);
        solvePair(0.0f, 0.0f, it, balance, bp, t, ia);
        const float bpNew = hvRaw - r5 * (it + neonAmps + i1a + i1b);
        const float bpaNew = bpNew - r6 * (i1a + i1b);
        bp += 0.5f * (bpNew - bp);
        bpa += 0.5f * (bpaNew - bpa);
    }
    bplus = bp, bplusA = bpa, v1aK = vk, v1aP = vp, v1aG = 0.0f, v1bI = i1b, ltpT = t, ltpIa = ia, qIe = logIe;
    lastI1a = i1a, lastI1b = i1b, lastIa = ia, lastIb = it - ia;
    // the coupling capacitors charged to where they sit
    c14v = vp - i1b * r16;   // C14: V1A's plate on one side, the tap (through R13) on the other
    c15.lp = bpa - i1b * r14;
    c16.lp = i1b * (r15 + r16);
    c19.lp = bp - rPlate2 * ia;
    c20.lp = bp - rPlate2 * (it - ia);
    c34.lp = 0.0f;
    lastOut = 0.0f;
    diodeV = 0.0f;
    dc = {bp, bpa, 0.0f, vp, vk, bpa - i1b * r14, i1b * (r15 + r16), bp - rPlate2 * ia, bp - rPlate2 * (it - ia), t, it};
}

void Circuit::prepare(float sampleRate)
{
    prepareTables();
    rate = 2.0f * std::max(8000.0f, sampleRate);   // twice over
    dt = 1.0f / rate;
    c15.set(1.0f / (2.0f * pi * 470e3f * 100e-9f), rate);  // C15 / C16 into R17 / R18
    c16.set(1.0f / (2.0f * pi * 470e3f * 100e-9f), rate);
    c19.set(1.0f / (2.0f * pi * 267e3f * 220e-9f), rate);  // C19 / C20 into U3A's inputs
    c20.set(1.0f / (2.0f * pi * 267e3f * 220e-9f), rate);
    c34.set(1.0f / (2.0f * pi * 12.2e3f * 10e-6f), rate);  // C34 into R42 + R43
    // the half-band filter: a Blackman-windowed sinc at the original rate's Nyquist, a little under
    constexpr int mid = taps / 2;
    float sum = 0.0f;
    for (int n = 0; n < taps; ++n) {
        const float x = static_cast<float>(n - mid);
        const float fc = 0.25f;   // of the oversampled rate: every other tap is zero
        const float sinc = n == mid ? 2.0f * fc : std::sin(2.0f * pi * fc * x) / (pi * x);
        const float w = 0.42f - 0.5f * std::cos(2.0f * pi * n / (taps - 1)) + 0.08f * std::cos(4.0f * pi * n / (taps - 1));
        fir[static_cast<std::size_t>(n)] = sinc * w;
        sum += sinc * w;
    }
    for (float& h : fir) h /= sum;
    for (int n = 0; n < taps; ++n)   // the zeros exact, so they can be skipped
        if (n != mid && (n - mid) % 2 == 0) fir[static_cast<std::size_t>(n)] = 0.0f;
    upHistory.fill(0.0f);
    downHistory.fill(0.0f);
    upPos = downPos = 0;
    carrierPhase = 0.0;
    lastCarrier = 0.0f;
    apcCap = 4.0f, apcCharging = true, monoHigh = false, monoLeft = 0.0f, apcPending = 0.0f, apcOut = 0.0f;
    solveDc(0.5f);
}

Bias Circuit::bias() const { return dc; }

float Circuit::apcStep(bool syncEdge, const Settings& s)
{
    constexpr float vcc = 12.0f, high = vcc * 2.0f / 3.0f, low = vcc / 3.0f;
    const float tauDischarge = 1e3f * 10e-9f;                                        // R41, C30
    // R44 + RV5 + R41 on C30; played from MIDI, the charge that makes the note's period
    // (charging and discharging each take tau ln 2 between the 556's thresholds)
    const float tauCharge = s.apcHzPlayed > 0.0f ? std::max(1e-6f, 1.0f / (s.apcHzPlayed * 0.6931472f) - tauDischarge)
                                                 : (1e3f + 500e3f * (1.0f - s.apcPitch) + 1e3f) * 10e-9f;
    const float pulse = apcPulseSeconds(s.apcPulse);
    if (syncEdge) {   // Q3 empties C30: the astable starts its cycle again, below its trigger
        apcCap = 0.0f;
        apcCharging = true;
    }
    float t = 0.0f, current = 0.0f;
    const auto edge = [&](float height, float at) {   // a step, band-limited across this sample and the last
        const float u = at / dt;
        apcPending += height * (1.0f - u) * (1.0f - u) * 0.5f;
        current -= height * u * u * 0.5f;
    };
    for (int events = 0; events < 32 && t < dt; ++events) {
        const float tAstable = apcCharging ? tauCharge * std::log(std::max(1e-6f, (vcc - apcCap) / (vcc - high)))
                                           : tauDischarge * std::log(std::max(1.0f, apcCap / low));
        const float tMono = monoHigh ? std::max(0.0f, monoLeft) : std::numeric_limits<float>::infinity();
        const float ta = std::max(0.0f, tAstable), remaining = dt - t;
        // what comes first: the astable's threshold (1), the monostable's end (2), or the sample's end
        const int which = ta <= tMono && ta <= remaining ? 1 : (tMono <= remaining ? 2 : 0);
        const float next = which == 1 ? ta : which == 2 ? tMono : remaining;
        apcCap = apcCharging ? vcc - (vcc - apcCap) * std::exp(-next / tauCharge) : apcCap * std::exp(-next / tauDischarge);
        if (monoHigh) monoLeft -= next;
        t += next;
        if (which == 1) {
            if (apcCharging) {   // to 2/3: the output falls, and its fall triggers the monostable
                apcCap = high;
                apcCharging = false;
                if (!monoHigh) {
                    monoHigh = true;
                    monoLeft = pulse;
                    edge(vcc, t);
                }
            } else {
                apcCap = low;
                apcCharging = true;
            }
        } else if (which == 2) {
            monoHigh = false;
            edge(-vcc, t);
        } else {
            break;   // the sample's end
        }
    }
    const float out = apcPending;   // a sample late, so the step's lead-in can be added to it
    apcPending = (monoHigh ? vcc : 0.0f) + current;
    return c34.run(out) * (2.2e3f / (10e3f + 2.2e3f));   // C34, R42 / R43
}

float Circuit::step(float in, float modIn, const Settings& s)
{
    // the carrier - the sine at the CAR jack, or the track itself - and the comparator squaring
    // it (60 mV of hysteresis) for the hard sync
    carrierPhase += static_cast<double>(s.carrierHz * dt);
    if (carrierPhase >= 1.0) carrierPhase -= 1.0;
    const float car = taper(s.carrierLevel) * (s.trackCarrier() ? std::clamp(in, -1.5f, 1.5f) : std::sin(2.0f * pi * static_cast<float>(carrierPhase)));
    const bool rising = lastCarrier < 0.03f && car >= 0.03f;
    lastCarrier = car < -0.03f ? car : (car >= 0.03f ? car : lastCarrier);

    // the source at MOD_SUM: the track at the jack, or the oscillator through RV7
    float vSource, rSource;
    if (s.source == Settings::input || s.usesTrack()) {   // a track at the jack: this one, or the other
        vSource = (s.usesTrack() ? modIn : in) * driveVolts(s.drive);
        rSource = sourceOhms;
    } else {
        const float w = taper(s.drive);
        gateNow += (s.apcGate - gateNow) * 0.002f;   // a note's start and end, without a click
        vSource = apcStep(s.source == Settings::apcSync && rising, s) * w * gateNow;
        rSource = 100e3f * w * (1.0f - w) + 1.8e3f * (1.0f - w) + 50.0f;
    }
    // the feedback: U3B, the clipper, RV4, R40
    const float w = taper(s.feedback);
    if (w > 0.0f) diodeV = solveClipper(railClip(-fbGain * lastOut), s.clip, diodeV);
    const float rFeedback = r40 + rv4 * w * (1.0f - w);
    const float gSum = 1.0f / rSource + 1.0f / rFeedback + 1.0f / r9;
    const float vSum = (vSource / rSource + diodeV * w / rFeedback) / gSum, rSum = 1.0f / gSum + r10;

    // V1A: its grid (conducting above the cathode, through the stopper), then its plate
    const float vk = v1aK;
    float ig = 0.0f;
    if (vSum <= vk) {
        v1aG = vSum;
    } else {
        float vg = std::clamp(v1aG, vk, vSum);
        for (int n = 0; n < 6; ++n) {
            const float x = std::max(0.0f, vg - vk), root = std::sqrt(x);
            const float f = (vSum - vg) / rSum - gridK * x * root;
            const float df = -1.0f / rSum - 1.5f * gridK * root;
            const float next = std::clamp(vg - f / df, vk, vSum);
            if (std::fabs(next - vg) < 1e-6f) { vg = next; break; }
            vg = next;
        }
        v1aG = vg;
        const float x = std::max(0.0f, vg - vk);
        ig = gridK * x * std::sqrt(x);
    }
    float i1a = 0.0f;
    solvePlate(v1aG - vk, vk, bplusA, v1aP, i1a);
    v1aK += dt / c13 * (i1a + ig - v1aK / r12);

    // V1B, the cathodyne: its grid is V1A's plate less what C14 holds, and C14 charges through
    // R13 towards the tap - only the tap's DC reaches the grid, not its signal
    const float v1bGrid = v1aP - c14v;
    v1bI = solveCathodyne(v1bGrid, bplusA, v1bI);
    c14v += dt / (1e6f * 22e-9f) * (v1bGrid - v1bI * r16);
    const float modN = c15.run(bplusA - v1bI * r14), modP = c16.run(v1bI * (r15 + r16));

    // Q1 and the long-tailed pair
    const float it = solveTail(vBias + carrierGain * car, qIe);
    solvePair(modP, modN, it, s.balance, bplus, ltpT, ltpIa);
    const float ib = it - ltpIa;
    const float dA = c19.run(bplus - rPlate2 * ltpIa), dB = c20.run(bplus - rPlate2 * ib);
    const float out = railClip(diffGain * (dB - dA) + cmLeak * 0.5f * (dA + dB));
    lastOut = out;

    // the supply sags with what is drawn
    const float iR5 = (hvRaw - bplus) / r5, iR6 = (bplus - bplusA) / r6;
    bplus += dt / c10 * (iR5 - iR6 - it - neonAmps);
    bplusA += dt / c11 * (iR6 - i1a - v1bI);
    return out;
}

void Circuit::upsample(Up& u, float x, float& even, float& odd) const
{
    u.pos = (u.pos + half - 1) % half;
    u.history[static_cast<std::size_t>(u.pos)] = u.history[static_cast<std::size_t>(u.pos + half)] = 2.0f * x;
    const float* h = &u.history[static_cast<std::size_t>(u.pos)];
    even = 0.0f;
    for (int k = 0; k < half; ++k) even += fir[static_cast<std::size_t>(2 * k)] * h[k];
    odd = fir[static_cast<std::size_t>(taps / 2)] * h[taps / 4];
}

void Circuit::process(const float* in, float* out, unsigned int frames, const Settings& s, const float* mod)
{
    const float gain = std::pow(10.0f, s.outputDb / 20.0f) / rail;   // the op amp's swing is full scale
    for (unsigned int i = 0; i < frames; ++i) {
        float modEven = 0.0f, modOdd = 0.0f;   // the other track, upsampled the same way
        if (s.usesTrack()) upsample(upMod, mod ? mod[i] : 0.0f, modEven, modOdd);
        // up: the input interleaved with zeros, filtered - each output a sum over one phase of
        // the taps (the even ones for the sample, the odd ones for the zero after it)
        upPos = (upPos + half - 1) % half;
        upHistory[static_cast<std::size_t>(upPos)] = upHistory[static_cast<std::size_t>(upPos + half)] = 2.0f * in[i];
        const float* x = &upHistory[static_cast<std::size_t>(upPos)];   // x[k]: k samples ago
        float even = 0.0f, odd = 0.0f;
        for (int k = 0; k < half; ++k) even += fir[static_cast<std::size_t>(2 * k)] * x[k];
        odd = fir[static_cast<std::size_t>(taps / 2)] * x[taps / 4];   // the odd phase is all zeros but the centre
        const float a = step(even, modEven, s), b = step(odd, modOdd, s);
        // down: filtered, every second one kept (the zero taps skipped)
        for (const float v : {a, b}) {   // newest last, at the window's front
            downPos = (downPos + taps - 1) % taps;
            downHistory[static_cast<std::size_t>(downPos)] = downHistory[static_cast<std::size_t>(downPos + taps)] = v;
        }
        const float* y = &downHistory[static_cast<std::size_t>(downPos)];   // y[k]: k samples ago
        float acc = fir[static_cast<std::size_t>(taps / 2)] * y[taps / 2];
        for (int k = 0; k < taps; k += 2) acc += fir[static_cast<std::size_t>(k)] * y[k];
        out[i] = acc * gain;
    }
}

}  // namespace vacmod
