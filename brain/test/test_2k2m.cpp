// The 2K2M compressor on the bench: the circuit as the netlist has it, and with the changes the
// bench argues for, measured side by side - gain, the static curve, attack and release, thump,
// harmonics, and how far the control voltage overshoots.
#include "MIXER/TUBE2K2M/Tube2k2m.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int fails = 0;
void ck(const char* what, bool ok)
{
    std::printf("%s %s\n", ok ? "  ok " : "FAIL ", what);
    if (!ok) ++fails;
}

constexpr float rate = 48000.0f;
constexpr float pi = 3.14159265f;

struct Run {
    std::vector<float> out, cv;
    float most = 0.0f;   // gain reduction
    float v2Grid = -100.0f;
};

/// Run @p in (mono, both channels) through @p unit, recording the output and C_t per sample.
Run run(k2m::Unit& unit, const std::vector<float>& in, const k2m::Settings& s)
{
    Run r;
    r.out.resize(in.size());
    r.cv.resize(in.size());
    for (std::size_t at = 0; at < in.size(); at += 64) {
        const unsigned int n = static_cast<unsigned int>(std::min<std::size_t>(64, in.size() - at));
        float l[64], rr[64];
        for (unsigned int i = 0; i < n; ++i) l[i] = rr[i] = in[at + i];
        // one sample at a time, to record C_t as it moves
        for (unsigned int i = 0; i < n; ++i) {
            r.most = std::max(r.most, unit.process(l + i, rr + i, 1, s, nullptr));
            r.v2Grid = std::max(r.v2Grid, unit.lastV2Grid());
            r.out[at + i] = l[i];
            r.cv[at + i] = unit.controlVoltage();
        }
    }
    return r;
}

std::vector<float> sine(float hz, float amp, float seconds)
{
    std::vector<float> v(static_cast<std::size_t>(seconds * rate));
    for (std::size_t i = 0; i < v.size(); ++i) v[i] = amp * std::sin(2.0f * pi * hz * static_cast<float>(i) / rate);
    return v;
}

float rms(const std::vector<float>& v, std::size_t from, std::size_t to)
{
    double sum = 0.0;
    for (std::size_t i = from; i < to; ++i) sum += static_cast<double>(v[i]) * v[i];
    return static_cast<float>(std::sqrt(sum / static_cast<double>(to - from)));
}

float db(float x) { return 20.0f * std::log10(std::max(x, 1e-9f)); }

/// Harmonic @p h of @p hz in v[from, to) (a DFT bin), amplitude.
float harmonic(const std::vector<float>& v, std::size_t from, std::size_t to, float hz)
{
    double re = 0.0, im = 0.0;
    for (std::size_t i = from; i < to; ++i) {
        const double ph = 2.0 * 3.14159265358979 * hz * static_cast<double>(i) / rate;
        re += v[i] * std::cos(ph);
        im += v[i] * std::sin(ph);
    }
    return static_cast<float>(2.0 * std::sqrt(re * re + im * im) / static_cast<double>(to - from));
}

/// The time C_t takes to cover 63 % of its way from @p from to where it settles, after @p start.
float timeConstant(const std::vector<float>& cv, std::size_t start, std::size_t end)
{
    const float a = cv[start], b = cv[end - 1];
    const float target = a + 0.632f * (b - a);
    for (std::size_t i = start; i < end; ++i)
        if ((b < a && cv[i] <= target) || (b > a && cv[i] >= target)) return static_cast<float>(i - start) / rate;
    return -1.0f;
}

void bench(const char* name, const k2m::Circuit& circuit)
{
    std::printf("\n=== %s ===\n", name);
    k2m::Settings s;
    s.threshold = 0.0f;   // no sidechain: the small-signal gain
    {
        k2m::Unit u(circuit);
        u.prepare(rate);
        const auto in = sine(1000.0f, 0.01f, 0.5f);
        const Run r = run(u, in, s);
        const float g = db(rms(r.out, 12000, 24000) / rms(in, 12000, 24000));
        std::printf("  idle gain at 1 kHz, small signal: %+.2f dB\n", static_cast<double>(g));
        ck("small-signal gain is unity (normalized)", std::fabs(g) < 0.5f);
    }
    // the static curve: a 1 kHz tone at rising levels, THRESHOLD half way
    s.attack = 0.3f;
    s.release = 0.3f;
    float lastOut = -200.0f;
    bool finite = true;
    for (float th : {0.6f, 1.0f}) {
    s.threshold = th;
    std::printf("  static curve (THRESHOLD %.1f, 1 kHz):  in dBFS -> out dBFS, GR, C_t\n", static_cast<double>(th));
    for (float lvl = -40.0f; lvl <= 6.01f; lvl += 6.0f) {
        k2m::Unit u(circuit);
        u.prepare(rate);
        const auto in = sine(1000.0f, std::pow(10.0f, lvl / 20.0f), 1.5f);
        const Run r = run(u, in, s);
        for (float x : r.out) finite = finite && std::isfinite(x);
        const float o = db(rms(r.out, 48000, 72000) * 1.41421f);
        std::printf("    %+6.1f -> %+6.1f   GR %5.1f dB   C_t %+6.2f V   V2 grid max %+5.2f V\n", static_cast<double>(lvl), static_cast<double>(o),
                    static_cast<double>(r.most), static_cast<double>(r.cv[r.cv.size() - 1]), static_cast<double>(r.v2Grid));
        lastOut = o;
    }
    }
    ck("output stays finite", finite);
    ck("compresses: +6 dBFS in comes out under +6", lastOut < 6.0f);
    // attack and release: a tone stepping from -30 to 0 dBFS and back
    s.threshold = 1.0f;
    std::printf("  attack / release (THRESHOLD 1.0, 1 kHz, -30 -> 0 -> -30 dBFS), time constant of C_t:\n");
    for (float att : {0.0f, 0.1f, 0.3f, 1.0f}) {
        k2m::Unit u(circuit);
        u.prepare(rate);
        auto in = sine(1000.0f, 1.0f, 3.0f);
        for (std::size_t i = 0; i < in.size(); ++i)
            if (i < 24000 || i >= 72000) in[i] *= 0.0316f;
        s.attack = att;
        s.release = 0.3f;
        const Run r = run(u, in, s);
        // overshoot: the deepest C_t against where it settles under the tone
        const float deepest = *std::min_element(r.cv.begin() + 24000, r.cv.begin() + 72000);
        const float settled = r.cv[71999];
        std::printf("    ATTACK %.1f: attack %6.1f ms   release %6.0f ms   C_t settles %+6.2f V, deepest %+6.2f V\n", static_cast<double>(att),
                    static_cast<double>(timeConstant(r.cv, 24000, 72000) * 1000.0f), static_cast<double>(timeConstant(r.cv, 72000, in.size()) * 1000.0f),
                    static_cast<double>(settled), static_cast<double>(deepest));
    }
    // thump: a 3 kHz burst; what comes out under 40 Hz (the control voltage moving V1's plate)
    {
        k2m::Unit u(circuit);
        u.prepare(rate);
        auto in = sine(3000.0f, 0.5f, 1.5f);
        for (std::size_t i = 0; i < in.size(); ++i)
            if (i < 12000 || i >= 36000) in[i] = 0.0f;
        s.attack = 0.1f;
        s.release = 0.2f;
        const Run r = run(u, in, s);
        // a 4-pole low-pass at 40 Hz, then the peak
        float a[4] = {0, 0, 0, 0}, peak = 0.0f, before = 0.0f;
        const float g = 1.0f - std::exp(-2.0f * pi * 40.0f / rate);
        for (std::size_t i = 0; i < r.out.size(); ++i) {
            a[0] += g * (r.out[i] - a[0]);
            for (int k = 1; k < 4; ++k) a[k] += g * (a[k - 1] - a[k]);
            if (i < 12000) before = std::max(before, std::fabs(a[3]));   // settling, before the burst
            else peak = std::max(peak, std::fabs(a[3]));
        }
        const float tone = rms(r.out, 30000, 36000) * 1.41421f;
        std::printf("  thump (3 kHz burst at -6 dBFS, GR %.1f dB): under 40 Hz peaks at %.1f dB against the tone (%.1f dB before it)\n",
                    static_cast<double>(r.most), static_cast<double>(db(peak / tone)), static_cast<double>(db(before / tone)));
    }
    // harmonics: 200 Hz at -12 dBFS with no compression, DRIVE half and full, CLEAN and CRUNCH
    s.threshold = 0.0f;
    for (int crunch = 0; crunch < 2; ++crunch)
        for (float drv : {0.5f, 0.8f}) {
            k2m::Unit u(circuit);
            u.prepare(rate);
            s.crunch = crunch != 0;
            s.drive = drv;
            const auto in = sine(200.0f, 0.25f, 1.0f);
            const Run r = run(u, in, s);
            const float h1 = harmonic(r.out, 24000, 48000, 200.0f), h2 = harmonic(r.out, 24000, 48000, 400.0f), h3 = harmonic(r.out, 24000, 48000, 600.0f);
            std::printf("  %s DRIVE %.1f, 200 Hz at -12 dBFS: H2 %6.1f dB  H3 %6.1f dB   (V2 grid max %+.2f V)\n", crunch ? "CRUNCH" : "CLEAN ",
                        static_cast<double>(drv), static_cast<double>(db(h2 / h1)), static_cast<double>(db(h3 / h1)), static_cast<double>(r.v2Grid));
        }
    s.crunch = false;
    s.drive = 0.5f;
    // the cost: a second of stereo
    {
        k2m::Unit u(circuit);
        u.prepare(rate);
        std::vector<float> l = sine(100.0f, 0.5f, 1.0f), r = l;
        s.threshold = 0.6f;
        const auto t0 = std::chrono::steady_clock::now();
        for (std::size_t at = 0; at + 256 <= l.size(); at += 256) u.process(l.data() + at, r.data() + at, 256, s, nullptr);
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  cost: %.1f ms per second of stereo audio\n", us / 1000.0);
    }
}

}  // namespace

int main()
{
    bench("rev 1: 2k2m_fixed.net (single-ended V1, T2 1:1+1, sidechain from V1's grid node)", k2m::rev1());
    k2m::Circuit c = k2m::rev1();
    c.pushPull = true;
    bench("rev 1 + push-pull V1 only", c);
    c = k2m::rev1();
    c.scSource = k2m::Circuit::scOutput;
    bench("rev 1 + feedback sidechain only", c);
    bench("rev 2: push-pull V1, feedback sidechain 470k/220k, T2 10k:10k CT, RV_THR linear", k2m::rev2());
    // what rev 2 promises, checked
    {
        k2m::Settings s;
        s.threshold = 1.0f;
        float last = -200.0f;
        bool rising = true;
        for (float lvl = -30.0f; lvl <= 6.01f; lvl += 6.0f) {
            k2m::Unit u(k2m::rev2());
            u.prepare(rate);
            const auto in = sine(1000.0f, std::pow(10.0f, lvl / 20.0f), 1.0f);
            const Run r = run(u, in, s);
            const float o = db(rms(r.out, 36000, 48000));
            rising = rising && o > last;
            last = o;
        }
        ck("rev 2: more in is always more out (no over-compression)", rising);
        k2m::Unit u(k2m::rev2());
        u.prepare(rate);
        auto in = sine(3000.0f, 0.5f, 1.0f);
        for (std::size_t i = 0; i < 12000; ++i) in[i] = 0.0f;
        s.attack = 0.1f;
        const Run r = run(u, in, s);
        float a[4] = {0, 0, 0, 0}, peak = 0.0f;
        const float g = 1.0f - std::exp(-2.0f * pi * 40.0f / rate);
        for (std::size_t i = 0; i < r.out.size(); ++i) {
            a[0] += g * (r.out[i] - a[0]);
            for (int k = 1; k < 4; ++k) a[k] += g * (a[k - 1] - a[k]);
            peak = std::max(peak, std::fabs(a[3]));
        }
        ck("rev 2: the thump is 25 dB under the signal", db(peak / (rms(r.out, 36000, 48000) * 1.41421f)) < -25.0f && r.most > 5.0f);
    }
    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
